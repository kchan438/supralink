package main

import (
	"archive/zip"
	"bytes"
	"context"
	"debug/pe"
	"encoding/binary"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"net/http"
	"os"
	"path/filepath"
	"slices"
	"sort"
	"strconv"
	"strings"
	"sync"
	"testing/fstest"
	"time"
)

const releaseArchive = "SupraLink-Installer-T24081I-Fullscreen-Windows.zip"
const dashboardArchive = "SupraLink-Dashboard.zip"
const githubRepoAPI = "https://api.github.com/repos/kchan438/supralink"
const backupPrefix = ".previous-"

var dashboardFiles = []string{"SupraLink.manifest", "SupraLink.xml", "SupraLink_ALL_Images.zip", "supralink-collector-qnx", "libSupraLink.so"}

var errLegacyDashboard = errors.New("this dashboard uses the old BoostDeck slot. Select Bundled dashboard or download an independent SupraLink release")
var errIncompatibleManifest = errors.New("dashboard manifest does not match the independent SupraLink registration. Select Bundled dashboard or download a compatible release")

type releaseOption struct {
	ID, Tag, Digest string
	Beta            bool
	Archive         string `json:",omitempty"`
}
type preparedRelease struct {
	Release releaseOption
	Files   map[string]string
}
type offlineStore struct {
	cache     sync.Mutex // Serializes cache repair, publication and verified snapshots.
	chart     sync.Mutex
	root, api string
	client    *http.Client
	releases  []releaseOption
}
type savedRelease struct {
	releaseOption
	ArchivePath string `json:",omitempty"`
}

type offlineView struct {
	Releases                    []releaseOption
	Saved                       []savedRelease
	Chart, ChartDigest, Message string
	ChartResult, ChartError     string
	PreferredID                 string
}

func (s *offlineStore) get(ctx context.Context, endpoint, accept string, limit int64) ([]byte, error) {
	req, err := http.NewRequestWithContext(ctx, "GET", s.api+endpoint, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Accept", accept)
	resp, err := s.client.Do(req)
	if err != nil {
		return nil, errors.New("Cannot reach GitHub. Check your internet connection and retry.")
	}
	defer resp.Body.Close()
	if resp.StatusCode != 200 {
		return nil, fmt.Errorf("GitHub returned HTTP %d. Check repository access and that the requested file is published.", resp.StatusCode)
	}
	return limitedRead(resp.Body, limit)
}

func limitedRead(r io.Reader, limit int64) ([]byte, error) {
	data, err := io.ReadAll(io.LimitReader(r, limit+1))
	if err != nil {
		return nil, err
	}
	if int64(len(data)) > limit {
		return nil, errors.New("download exceeds the supported file size")
	}
	return data, nil
}

func (s *offlineStore) refreshReleases(ctx context.Context) error {
	var options []releaseOption
	for page := 1; ; page++ {
		data, err := s.get(ctx, fmt.Sprintf("/releases?per_page=100&page=%d", page), "application/vnd.github+json", 8<<20)
		if err != nil {
			return err
		}
		var releases []struct {
			Tag               string `json:"tag_name"`
			Draft, Prerelease bool
			Assets            []struct {
				ID           int64
				Name, Digest string
			}
		}
		if err = json.Unmarshal(data, &releases); err != nil {
			return err
		}
		for _, r := range releases {
			if r.Draft || r.Tag == "" {
				continue
			}
			var selected releaseOption
			for _, a := range r.Assets {
				if (a.Name != releaseArchive && a.Name != dashboardArchive) || a.ID <= 0 || !strings.HasPrefix(a.Digest, "sha256:") || !sha256Text.MatchString(a.Digest[7:]) {
					continue
				}
				selected = releaseOption{ID: strconv.FormatInt(a.ID, 10), Tag: r.Tag, Digest: a.Digest[7:], Beta: r.Prerelease}
				if a.Name == dashboardArchive {
					selected.Archive = dashboardArchive
					break
				}
			}
			if selected.ID != "" {
				options = append(options, selected)
			}
		}
		if len(releases) < 100 {
			break
		}
	}
	// Keep GitHub's release order within the stable and prerelease groups.
	sort.SliceStable(options, func(i, j int) bool { return !options[i].Beta && options[j].Beta })
	s.cache.Lock()
	s.releases = options
	s.cache.Unlock()
	return nil
}

func (o releaseOption) archiveName() string {
	if o.Archive == dashboardArchive {
		return dashboardArchive
	}
	return releaseArchive
}

func (s *offlineStore) chartPath() string {
	return filepath.Join(s.root, "compatibility-registry.json")
}

func (s *offlineStore) refreshChart(ctx context.Context) error {
	data, err := s.get(ctx, "/contents/installer/compatibility-registry.json", "application/vnd.github.raw", 2<<20)
	if err != nil {
		return err
	}
	if _, err = parseCompatibilityRegistry(data); err != nil {
		return err
	}
	s.chart.Lock()
	defer s.chart.Unlock()
	if err = os.MkdirAll(s.root, 0700); err != nil {
		return err
	}
	return writeCacheFile(s.chartPath(), data)
}

func (s *offlineStore) registry() (firmwareRegistry, string, string) {
	s.chart.Lock()
	defer s.chart.Unlock()
	if info, err := os.Stat(s.chartPath()); err == nil && info.Size() <= 2<<20 {
		if data, err := readLocalFile(s.chartPath(), 2<<20); err == nil {
			if r, err := parseCompatibilityRegistry(data); err == nil {
				return r, "Saved " + info.ModTime().Local().Format("2006-01-02 15:04 MST"), digest(data)
			}
		}
		return compatibilityRegistry, "Bundled chart (saved chart unreadable)", digest(compatibilityData)
	}
	return compatibilityRegistry, "Bundled chart", digest(compatibilityData)
}

func (s *offlineStore) saved(id string) (preparedRelease, string, error) {
	n, err := strconv.ParseInt(id, 10, 64)
	if err != nil || n <= 0 || strconv.FormatInt(n, 10) != id {
		return preparedRelease{}, "", errors.New("invalid download selection")
	}
	parent := filepath.Join(s.root, "releases")
	dir := filepath.Join(parent, id)
	if _, err := os.Stat(dir); errors.Is(err, fs.ErrNotExist) {
		// Publication can be interrupted after the old copy was moved aside.
		backup := filepath.Join(parent, backupPrefix+id)
		if err := os.Rename(backup, dir); err != nil {
			dir = backup
		}
	}
	data, err := readLocalFile(filepath.Join(dir, "release.json"), 64<<10)
	var meta preparedRelease
	if err != nil || json.Unmarshal(data, &meta) != nil || meta.Release.ID != id || !sha256Text.MatchString(meta.Release.Digest) {
		return preparedRelease{}, "", errors.New("download this release before going offline")
	}
	return meta, dir, nil
}

func (s *offlineStore) view(message string) offlineView {
	_, chart, chartDigest := s.registry()
	s.cache.Lock()
	defer s.cache.Unlock()
	v := offlineView{Releases: s.releases, Chart: chart, ChartDigest: chartDigest, Message: message}
	var damaged []string
	var legacy []string
	var incompatible []string
	dirs, _ := os.ReadDir(filepath.Join(s.root, "releases"))
	seen := make(map[string]bool, len(dirs))
	var recent time.Time
	for _, entry := range dirs {
		id := strings.TrimPrefix(entry.Name(), backupPrefix)
		if !entry.IsDir() || strings.HasPrefix(id, ".") || seen[id] {
			continue
		}
		seen[id] = true
		meta, dir, err := s.saved(id)
		if err != nil {
			if n, e := strconv.ParseInt(id, 10, 64); e == nil && n > 0 {
				damaged = append(damaged, "release "+id)
			}
			continue
		}

		if _, err := readyPayload(dir, meta); errors.Is(err, errLegacyDashboard) {
			legacy = append(legacy, meta.Release.Tag)
			continue
		} else if errors.Is(err, errIncompatibleManifest) {
			incompatible = append(incompatible, meta.Release.Tag)
			continue
		} else if err != nil {
			damaged = append(damaged, meta.Release.Tag)
			continue
		}
		// A verified payload installs on its own. Keep the original archive
		// path optional when the archive has been moved or removed.
		archive := filepath.Join(dir, meta.Release.archiveName())
		if info, err := os.Stat(archive); err != nil || !info.Mode().IsRegular() || info.Size() == 0 {
			archive = ""
		}
		v.Saved = append(v.Saved, savedRelease{meta.Release, archive})
		if info, err := os.Stat(filepath.Join(dir, "release.json")); err == nil && info.ModTime().After(recent) {
			recent, v.PreferredID = info.ModTime(), meta.Release.ID
		}
	}
	if len(damaged) != 0 {
		v.Message = strings.TrimSpace(v.Message + "\nDownload the offline files again for " + strings.Join(damaged, ", ") + ".")
	}
	if len(legacy) != 0 {
		v.Message = strings.TrimSpace(v.Message + "\nSaved releases using the old BoostDeck slot: " + strings.Join(legacy, ", ") + ". Choose Bundled dashboard or download an independent SupraLink release.")
	}
	if len(incompatible) != 0 {
		v.Message = strings.TrimSpace(v.Message + "\nSaved releases with incompatible dashboard manifests: " + strings.Join(incompatible, ", ") + ". Choose Bundled dashboard or download a compatible SupraLink release.")
	}
	sort.Slice(v.Saved, func(i, j int) bool {
		a, _ := strconv.ParseInt(v.Saved[i].ID, 10, 64)
		b, _ := strconv.ParseInt(v.Saved[j].ID, 10, 64)
		return a > b
	})
	return v
}

func (s *offlineStore) build(id string) (dashboardBuild, error) {
	b := bundledBuild()
	b.registry, _, _ = s.registry()
	if id == "" {
		return b, nil
	}
	s.cache.Lock()
	defer s.cache.Unlock()
	meta, dir, err := s.saved(id)
	if err != nil {
		return b, err
	}
	source, err := readyPayload(dir, meta)
	if errors.Is(err, errLegacyDashboard) || errors.Is(err, errIncompatibleManifest) {
		return b, err
	}
	if err != nil {
		return b, fmt.Errorf("the saved dashboard is damaged; download it again: %w", err)
	}
	b.release, b.source = meta.Release.Tag, source
	return b, nil
}

// Keep verified bytes for the lifetime of an install. A release may be repaired or
// replaced on disk after the vehicle check starts.
func readyPayload(dir string, meta preparedRelease) (fstest.MapFS, error) {
	if _, old := meta.Files["BoostDeck.manifest"]; old {
		return nil, errLegacyDashboard
	}
	files := fstest.MapFS{}
	var missing []string
	for _, name := range dashboardFiles {
		path := "payload/SupraLink/" + name
		data, err := readLocalFile(filepath.Join(dir, path), 32<<20)
		if err != nil || len(data) == 0 || digest(data) != meta.Files[name] {
			missing = append(missing, name)
			continue
		}
		if err := addDashboardFile(files, name, data); err != nil {
			return nil, err
		}
	}
	if len(missing) == 0 {
		return files, nil
	}

	archive, err := readLocalFile(filepath.Join(dir, meta.Release.archiveName()), 128<<20)
	if err != nil {
		return nil, err
	}
	if digest(archive) != meta.Release.Digest {
		return nil, errors.New("archive checksum mismatch")
	}
	recovered, err := readDashboardArchive(archive, missing)
	if err != nil {
		return nil, err
	}
	for _, name := range missing {
		path := "payload/SupraLink/" + name
		data := recovered[path].Data
		if digest(data) != meta.Files[name] {
			return nil, fmt.Errorf("checksum mismatch for %s", name)
		}
		files[path] = recovered[path]
	}
	// Every replacement has passed its digest before we change any files. A
	// partial repair leaves verified entries intact and can resume on next use.
	dest := filepath.Join(dir, "payload", "SupraLink")
	if err = os.MkdirAll(dest, 0700); err != nil {
		return nil, err
	}
	for _, name := range missing {
		if err = writeCacheFile(filepath.Join(dest, name), files["payload/SupraLink/"+name].Data); err != nil {
			return nil, err
		}
	}
	return files, nil
}

func readLocalFile(path string, limit int64) ([]byte, error) {
	info, err := os.Stat(path)
	if err != nil {
		return nil, err
	}
	if !info.Mode().IsRegular() || info.Size() > limit {
		return nil, fmt.Errorf("invalid cached file %s", filepath.Base(path))
	}
	f, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	return limitedRead(f, limit)
}

func writeCacheFile(path string, data []byte) error {
	f, err := os.CreateTemp(filepath.Dir(path), ".cache-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(data); err != nil {
		f.Close()
		return err
	}
	if err = f.Close(); err != nil {
		return err
	}
	return os.Rename(f.Name(), path)
}

// Older release ZIPs store only the Go Windows x64 executable. Its embed.FS
// directory holds a name string followed by a data string (address and length
// for each). Read those records without loading or executing the program.
// The caller checks the recovered bytes against the saved full SHA-256.
func legacyEmbeddedFile(exe []byte, name string) ([]byte, error) {
	image, err := pe.NewFile(bytes.NewReader(exe))
	if err != nil {
		return nil, err
	}
	header, ok := image.OptionalHeader.(*pe.OptionalHeader64)
	if !ok || image.Machine != pe.IMAGE_FILE_MACHINE_AMD64 {
		return nil, errors.New("invalid legacy x64 installer")
	}
	sliceAt := func(address, length uint64) []byte {
		for _, section := range image.Sections {
			start := header.ImageBase + uint64(section.VirtualAddress)
			if address < start || address-start > uint64(section.Size) || length > uint64(section.Size)-(address-start) {
				continue
			}
			offset := uint64(section.Offset) + (address - start)
			if offset <= uint64(len(exe)) && length <= uint64(len(exe))-offset {
				return exe[offset : offset+length]
			}
		}
		return nil
	}
	sec := image.Section(".rdata")
	if sec != nil {
		records := sliceAt(header.ImageBase+uint64(sec.VirtualAddress), uint64(sec.Size))
		for i := 0; i+32 <= len(records); i += 8 {
			if binary.LittleEndian.Uint64(records[i+8:]) != uint64(len(name)) {
				continue
			}
			addr := binary.LittleEndian.Uint64(records[i:])
			if !bytes.Equal(sliceAt(addr, uint64(len(name))), []byte(name)) {
				continue
			}
			size := binary.LittleEndian.Uint64(records[i+24:])
			if size > 0 && size <= 32<<20 {
				if data := sliceAt(binary.LittleEndian.Uint64(records[i+16:]), size); data != nil {
					return data, nil
				}
			}
		}
	}
	return nil, fmt.Errorf("legacy installer has no embedded %s", name)
}

func (s *offlineStore) reuseDownload(release releaseOption) bool {
	s.cache.Lock()
	defer s.cache.Unlock()
	meta, dir, err := s.saved(release.ID)
	if err != nil || meta.Release != release {
		return false
	}
	if _, err = readyPayload(dir, meta); err != nil {
		return false
	}
	archive, err := readLocalFile(filepath.Join(dir, meta.Release.archiveName()), 128<<20)
	if err != nil || digest(archive) != release.Digest {
		return false
	}
	now := time.Now()
	return os.Chtimes(filepath.Join(dir, "release.json"), now, now) == nil
}

func (s *offlineStore) download(ctx context.Context, id string) error {
	s.cache.Lock()
	index := slices.IndexFunc(s.releases, func(r releaseOption) bool { return r.ID == id })
	if index < 0 {
		s.cache.Unlock()
		return errors.New("refresh releases and select a published version")
	}
	release := s.releases[index]
	s.cache.Unlock()
	if s.reuseDownload(release) {
		return nil
	}
	archive, err := s.get(ctx, "/releases/assets/"+id, "application/octet-stream", 128<<20)
	if err != nil {
		return err
	}
	if digest(archive) != release.Digest {
		return errors.New("release archive SHA-256 differs from GitHub; retry the download")
	}
	payload, err := readDashboardArchive(archive, dashboardFiles)
	if err != nil {
		return err
	}
	parent := filepath.Join(s.root, "releases")
	if err = os.MkdirAll(parent, 0700); err != nil {
		return err
	}
	dir, err := os.MkdirTemp(parent, ".prepare-*")
	if err != nil {
		return err
	}
	defer os.RemoveAll(dir)
	dest := filepath.Join(dir, "payload", "SupraLink")
	if err = os.MkdirAll(dest, 0700); err != nil {
		return err
	}
	meta := preparedRelease{Release: release, Files: map[string]string{}}
	for _, name := range dashboardFiles {
		data := payload["payload/SupraLink/"+name].Data
		if err = os.WriteFile(filepath.Join(dest, name), data, 0600); err != nil {
			return err
		}
		meta.Files[name] = digest(data)
	}
	if err = os.WriteFile(filepath.Join(dir, meta.Release.archiveName()), archive, 0600); err != nil {
		return err
	}
	encoded, err := json.Marshal(meta)
	if err != nil {
		return err
	}
	if err = os.WriteFile(filepath.Join(dir, "release.json"), encoded, 0600); err != nil {
		return err
	}
	s.cache.Lock()
	defer s.cache.Unlock()
	final := filepath.Join(parent, release.ID)
	old := filepath.Join(parent, backupPrefix+release.ID)
	if err = os.Rename(dir, final); err == nil {
		_ = os.RemoveAll(old)
		return nil
	}
	if _, statErr := os.Stat(final); statErr != nil {
		return err
	}
	// Repair an existing damaged copy only after staging the full replacement.
	if err = os.RemoveAll(old); err != nil {
		return err
	}
	if err = os.Rename(final, old); err != nil {
		return err
	}
	if err = os.Rename(dir, final); err != nil {
		return errors.Join(err, os.Rename(old, final))
	}
	_ = os.RemoveAll(old)
	return nil
}

func readDashboardArchive(archive []byte, names []string) (fstest.MapFS, error) {
	z, err := zip.NewReader(bytes.NewReader(archive), int64(len(archive)))
	if err != nil {
		return nil, err
	}
	var legacy []byte
	if _, err := fs.Stat(z, "SupraLink/payload/BoostDeck/BoostDeck.manifest"); err == nil {
		return nil, errLegacyDashboard
	}
	if _, err := fs.Stat(z, "SupraLink/payload"); errors.Is(err, fs.ErrNotExist) {
		// Early vehicle-specific releases used a different top-level folder.
		legacy, err = readZipFile(z, "SupraLink/x64/SupraLinkInstaller.exe", 64<<20)
		if errors.Is(err, fs.ErrNotExist) {
			legacy, err = readZipFile(z, "SupraLink-T24081I/x64/SupraLinkInstaller.exe", 64<<20)
		}
		if err != nil {
			return nil, err
		}
		if _, err := legacyEmbeddedFile(legacy, "payload/BoostDeck/BoostDeck.manifest"); err == nil {
			return nil, errLegacyDashboard
		}
	}
	files := make(fstest.MapFS, len(names))
	for _, name := range names {
		path := "payload/SupraLink/" + name
		var data []byte
		if legacy == nil {
			data, err = readZipFile(z, "SupraLink/"+path, 32<<20)
		} else {
			data, err = legacyEmbeddedFile(legacy, path)
		}
		if err != nil {
			return nil, err
		}
		if err := addDashboardFile(files, name, data); err != nil {
			return nil, err
		}
	}
	return files, nil
}

func addDashboardFile(files fstest.MapFS, name string, data []byte) error {
	if name == "SupraLink.manifest" && !independentManifest(data) {
		return errIncompatibleManifest
	}
	if len(data) == 0 {
		return fmt.Errorf("empty dashboard file %s", name)
	}
	files["payload/SupraLink/"+name] = &fstest.MapFile{Data: data}
	return nil
}

func readZipFile(z *zip.Reader, name string, limit int64) ([]byte, error) {
	f, err := z.Open(name)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	return limitedRead(f, limit)
}
