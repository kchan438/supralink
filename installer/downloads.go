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
	"regexp"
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

// The folder of a release's dashboard files, as the installer embeds them.
const dashboardPayload = "payload/SupraLink/"

var releaseNumber = regexp.MustCompile(`^(v?[0-9][A-Za-z0-9.+-]{0,94}[A-Za-z0-9]|v?[0-9])$`)

// Earlier entries are preferred when a release publishes several formats.
func releaseArchives(tag string) []string {
	if !releaseNumber.MatchString(tag) || strings.Contains(tag, "..") || strings.HasSuffix(tag, ".lock") {
		return []string{dashboardArchive, releaseArchive}
	}
	prefix := "SupraLink-" + tag + "-T24081I-"
	return []string{prefix + "Dashboard.zip", dashboardArchive, prefix + "Installer-Windows.zip", releaseArchive}
}

type releaseOption struct {
	ID, Tag, Digest string
	Beta            bool
	Archive         string `json:",omitempty"`
	Local           bool   `json:",omitempty"` // Added from a ZIP on this PC (local.go)
}
type preparedRelease struct {
	Release     releaseOption
	Files       map[string]string
	ArchivePath string `json:",omitempty"` // The release ZIP in the Downloads folder; empty if it is kept with the files
}

// archivePath is where the release ZIP of a saved release in dir was put.
func (m preparedRelease) archivePath(dir string) string {
	if m.ArchivePath != "" {
		return m.ArchivePath
	}
	return filepath.Join(dir, m.Release.archiveName())
}

type offlineStore struct {
	lookup    sync.RWMutex // Do not approve a build against a superseded release list.
	cache     sync.Mutex   // Serializes cache repair, publication and verified snapshots.
	chart     sync.Mutex
	root, api string
	folder    string // The user's Downloads folder for release ZIPs; empty keeps them in the cache
	client    *http.Client
	releases  []releaseOption
	newest    string      // ID of the newest release (newest.go)
	unsaved   *releaseRef // Last lookup if newestFile could not be written. Protected by lookup.
}
type savedRelease struct {
	releaseOption
	ArchivePath string `json:",omitempty"`
	added       time.Time
}

type offlineView struct {
	Releases                    []releaseOption
	Saved                       []savedRelease
	Chart, ChartDigest, Message string
	ChartResult, ChartError     string
	PreferredID                 string
	NewestID                    string `json:",omitempty"` // Set after "Get newest release" saved it
	AddedID                     string `json:",omitempty"` // Set after "Add local build" saved it
	Newest                      string `json:",omitempty"` // The newest release number known (newest.go)
	BundledOutdated             bool   `json:",omitempty"` // The bundled dashboard is older than Newest
	Developer                   bool   `json:",omitempty"` // Developer mode: older releases install too (newest.go)
	NoConnection                bool   `json:",omitempty"` // GitHub could not be reached
}

// errNoConnection means the PC could not reach GitHub, as opposed to an error GitHub returned.
var errNoConnection = errors.New("Cannot reach GitHub. Check your internet connection and retry.")

func (s *offlineStore) get(ctx context.Context, endpoint, accept string, limit int64) ([]byte, error) {
	req, err := http.NewRequestWithContext(ctx, "GET", s.api+endpoint, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Accept", accept)
	resp, err := s.client.Do(req)
	if err != nil {
		return nil, errNoConnection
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
	s.lookup.Lock()
	defer s.lookup.Unlock()
	var options []releaseOption
	var newest releaseOption
	var latest time.Time
	for page := 1; ; page++ {
		data, err := s.get(ctx, fmt.Sprintf("/releases?per_page=100&page=%d", page), "application/vnd.github+json", 8<<20)
		if err != nil {
			return err
		}
		var releases []struct {
			Tag               string    `json:"tag_name"`
			Published         time.Time `json:"published_at"`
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
			archives := releaseArchives(r.Tag)
			best := len(archives)
			var selected releaseOption
			for _, a := range r.Assets {
				rank := slices.Index(archives, a.Name)
				checksum, ok := strings.CutPrefix(a.Digest, "sha256:")
				if rank < 0 || rank >= best || a.ID <= 0 || !ok || !sha256Text.MatchString(checksum) {
					continue
				}
				best = rank
				selected = releaseOption{ID: strconv.FormatInt(a.ID, 10), Tag: r.Tag, Digest: checksum, Beta: r.Prerelease, Archive: a.Name}
				if best == 0 {
					break
				}
			}
			if selected.ID != "" {
				options = append(options, selected)
				// Rank by release number first. Publication time breaks ties.
				if newest.ID == "" || preferRelease(selected.Tag, newest.Tag, r.Published.After(latest)) {
					newest, latest = selected, r.Published
				}
			}
		}
		if len(releases) < 100 {
			break
		}
	}
	// Keep GitHub's release order within the stable and prerelease groups.
	sort.SliceStable(options, func(i, j int) bool { return !options[i].Beta && options[j].Beta })
	s.cache.Lock()
	s.releases, s.newest = options, newest.ID
	s.cache.Unlock()
	if err := s.rememberNewest(newest); err != nil {
		// A failed write must not make a superseded or withdrawn asset eligible.
		s.unsaved = &releaseRef{ID: newest.ID, Tag: newest.Tag, Empty: newest.ID == ""}
		return fmt.Errorf("could not save the newest release for use at the car: %w", err)
	}
	s.unsaved = nil
	return nil
}

// newestRelease refreshes the list and returns the release with the highest
// release number, beta or not, that offers a SupraLink archive.
func (s *offlineStore) newestRelease(ctx context.Context) (releaseOption, error) {
	if err := s.refreshReleases(ctx); err != nil {
		return releaseOption{}, err
	}
	s.cache.Lock()
	defer s.cache.Unlock()
	index := slices.IndexFunc(s.releases, func(r releaseOption) bool { return r.ID == s.newest })
	if index < 0 {
		return releaseOption{}, errors.New("No published installer packages are available.")
	}
	return s.releases[index], nil
}

func (o releaseOption) archiveName() string {
	if slices.Contains(releaseArchives(o.Tag), o.Archive) {
		return o.Archive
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

func validAssetID(id string) bool {
	n, err := strconv.ParseInt(id, 10, 64)
	return err == nil && n > 0 && strconv.FormatInt(n, 10) == id
}

// Completed releases and their recoverable backups count. Staging directories do not.
func savedReleaseID(entry os.DirEntry) string {
	id := strings.TrimPrefix(entry.Name(), backupPrefix)
	if !entry.IsDir() || !validAssetID(id) {
		return ""
	}
	return id
}

func (s *offlineStore) saved(id string) (preparedRelease, string, error) {
	if localID.MatchString(id) {
		dir := filepath.Join(s.localRoot(), id)
		data, err := readLocalFile(filepath.Join(dir, "release.json"), 64<<10)
		var meta preparedRelease
		if err != nil || json.Unmarshal(data, &meta) != nil || meta.Release.ID != id || !meta.Release.Local ||
			!sha256Text.MatchString(meta.Release.Digest) {
			return preparedRelease{}, "", errors.New("add this local build again")
		}
		return meta, dir, nil
	}
	if !validAssetID(id) {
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
	s.lookup.RLock()
	defer s.lookup.RUnlock()
	newest := s.latestKnown()
	s.cache.Lock()
	defer s.cache.Unlock()
	v := offlineView{Chart: chart, ChartDigest: chartDigest, Message: message, Newest: newest.Tag,
		BundledOutdated: !bundledCurrent(newest.Tag), Developer: developerMode()}
	// Only the newest release is offered; older ones stay saved but hidden.
	for _, r := range s.releases {
		if newest.allows(r) {
			v.Releases = append(v.Releases, r)
		}
	}
	var damaged []string
	dirs, _ := os.ReadDir(filepath.Join(s.root, "releases"))
	seen := make(map[string]bool, len(dirs))
	var recent time.Time
	for _, entry := range dirs {
		id := savedReleaseID(entry)
		if id == "" || seen[id] {
			continue
		}
		seen[id] = true
		meta, dir, err := s.saved(id)
		if err != nil {
			damaged = append(damaged, "release "+id)
			continue
		}
		if !newest.allows(meta.Release) {
			continue
		}
		if _, err := readyPayload(dir, meta); err != nil {
			damaged = append(damaged, meta.Release.Tag)
			continue
		}
		// A verified payload installs on its own. Keep the original archive
		// path optional when the archive has been moved or removed.
		archive := meta.archivePath(dir)
		if info, err := os.Stat(archive); err != nil || !info.Mode().IsRegular() || info.Size() == 0 {
			archive = ""
		}
		v.Saved = append(v.Saved, savedRelease{releaseOption: meta.Release, ArchivePath: archive})
		if info, err := os.Stat(filepath.Join(dir, "release.json")); err == nil && info.ModTime().After(recent) {
			recent, v.PreferredID = info.ModTime(), meta.Release.ID
		}
	}
	if len(damaged) != 0 {
		v.Message = strings.TrimSpace(v.Message + "\nDownload the offline files again for " + strings.Join(damaged, ", ") + ".")
	}
	var damagedLocal []string
	var locals []os.DirEntry
	if developerMode() { // Local builds are for developers (newest.go).
		locals, _ = os.ReadDir(s.localRoot())
	}
	for _, entry := range locals {
		if !entry.IsDir() || !localID.MatchString(entry.Name()) {
			continue
		}
		meta, dir, err := s.saved(entry.Name())
		if err == nil {
			_, err = readyPayload(dir, meta)
		}
		if err != nil {
			damagedLocal = append(damagedLocal, entry.Name())
			continue
		}
		var added time.Time
		if info, err := os.Stat(filepath.Join(dir, "release.json")); err == nil {
			added = info.ModTime()
		}
		v.Saved = append(v.Saved, savedRelease{releaseOption: meta.Release, added: added})
		if added.After(recent) {
			recent, v.PreferredID = added, meta.Release.ID
		}
	}
	if len(damagedLocal) != 0 {
		v.Message = strings.TrimSpace(v.Message + "\nAdd these local builds again: " + strings.Join(damagedLocal, ", ") + ".")
	}
	if v.BundledOutdated && newest.Tag != "" && !slices.ContainsFunc(v.Saved, func(r savedRelease) bool { return !r.Local }) {
		v.Message = strings.TrimSpace(v.Message + "\n" + newest.Tag + " is the newest release. Choose Get newest release to install it.")
	}
	// Local builds first, the most recently added at the top, then releases from newest.
	sort.Slice(v.Saved, func(i, j int) bool {
		if v.Saved[i].Local != v.Saved[j].Local {
			return v.Saved[i].Local
		}
		if v.Saved[i].Local {
			return v.Saved[i].added.After(v.Saved[j].added)
		}
		a, _ := strconv.ParseInt(v.Saved[i].ID, 10, 64)
		b, _ := strconv.ParseInt(v.Saved[j].ID, 10, 64)
		return a > b
	})
	return v
}

func (s *offlineStore) build(id string) (dashboardBuild, error) {
	b := bundledBuild()
	if !s.lookup.TryRLock() {
		return b, errors.New("Wait for the release lookup to finish and try again.")
	}
	defer s.lookup.RUnlock()
	b.registry, _, _ = s.registry()
	newest := s.latestKnown()
	if id == "" {
		if !bundledIsRelease() && !developerMode() {
			return b, errors.New("The dashboard in this installer is a custom build, which installs in developer mode only. Choose Get newest release.")
		}
		if !bundledCurrent(newest.Tag) {
			return b, fmt.Errorf("This installer brings %s, but %s is newer. Choose Get newest release to install it.", dashboardRelease, newest.Tag)
		}
		return b, nil
	}
	s.cache.Lock()
	defer s.cache.Unlock()
	meta, dir, err := s.saved(id)
	if err != nil {
		return b, err
	}
	if meta.Release.Local && !developerMode() {
		return b, errors.New("Local builds install in developer mode only.")
	}
	if !meta.Release.Local && !newest.allows(meta.Release) {
		if newest.Empty {
			return b, errors.New("No published installer packages are available.")
		}
		return b, fmt.Errorf("%s is not the newest release. Choose Get newest release to install %s.", meta.Release.Tag, newest.Tag)
	}
	source, err := readyPayload(dir, meta)
	if err != nil {
		if meta.Release.Local {
			return b, fmt.Errorf("add this local build again: %w", err)
		}
		return b, fmt.Errorf("the saved dashboard is damaged; download it again: %w", err)
	}
	b.release, b.source = meta.Release.Tag, source
	return b, nil
}

// Keep verified bytes for the lifetime of an install. A release may be repaired or
// replaced on disk after the vehicle check starts.
func readyPayload(dir string, meta preparedRelease) (fstest.MapFS, error) {
	files := fstest.MapFS{}
	var missing []string
	required := dashboardFiles
	if _, ok := meta.Files[widgetDB]; ok {
		required = append(slices.Clone(required), widgetDB)
	}
	for _, name := range required {
		path := dashboardPayload + name
		data, err := readLocalFile(filepath.Join(dir, path), 32<<20)
		if err != nil || len(data) == 0 || digest(data) != meta.Files[name] {
			missing = append(missing, name)
			continue
		}
		files[path] = &fstest.MapFile{Data: data}
	}
	if meta.Release.Local {
		// Older versions could cache malformed layouts or mismatched binaries.
		// Local builds have no published archive to repair them from.
		if len(missing) != 0 {
			return nil, errors.New("missing or damaged local files")
		}
		local := make(map[string][]byte, len(required))
		for _, name := range required {
			local[name] = files[dashboardPayload+name].Data
		}
		if err := checkLocalPayload(local); err != nil {
			return nil, err
		}
		if _, ok := local[widgetDB]; !ok {
			delete(files, dashboardPayload+widgetDB)
		}
		return files, nil
	}
	if len(missing) == 0 && checkCachedWidgetDB(files) == nil {
		return files, nil
	}

	archive, err := readLocalFile(meta.archivePath(dir), 128<<20)
	if err != nil {
		return nil, err
	}
	if digest(archive) != meta.Release.Digest {
		return nil, errors.New("archive checksum mismatch")
	}
	recovered, err := readDashboardArchive(archive, dashboardFiles, meta.Release.archiveName())
	if err != nil {
		return nil, err
	}
	// Older installers extracted only the five base files even when the
	// published manifest and retained ZIP included a widget database.
	_, indexedWidget := meta.Files[widgetDB]
	widget := recovered[dashboardPayload+widgetDB]
	upgrade := !indexedWidget && widget != nil
	if upgrade {
		if meta.Files == nil {
			return nil, errors.New("missing cached release hashes")
		}
		meta.Files[widgetDB] = digest(widget.Data)
		missing = append(missing, widgetDB)
	}
	for _, name := range missing {
		path := dashboardPayload + name
		entry := recovered[path]
		if entry == nil || digest(entry.Data) != meta.Files[name] {
			return nil, fmt.Errorf("checksum mismatch for %s", name)
		}
		files[path] = entry
	}
	if err := checkCachedWidgetDB(files); err != nil {
		return nil, err
	}
	// Every replacement has passed its digest before we change any files. A
	// partial repair leaves verified entries intact and can resume on next use.
	dest := filepath.Join(dir, filepath.FromSlash(dashboardPayload))
	if err = os.MkdirAll(dest, 0700); err != nil {
		return nil, err
	}
	for _, name := range missing {
		if err = writeCacheFile(filepath.Join(dest, name), files[dashboardPayload+name].Data); err != nil {
			return nil, err
		}
	}
	if upgrade {
		encoded, err := json.Marshal(meta)
		if err != nil {
			return nil, err
		}
		metaPath := filepath.Join(dir, "release.json")
		info, err := os.Stat(metaPath)
		if err != nil {
			return nil, err
		}
		if err := writeCacheFile(metaPath, encoded); err != nil {
			return nil, err
		}
		// The library uses this date to select the most recently saved release.
		if err := os.Chtimes(metaPath, info.ModTime(), info.ModTime()); err != nil {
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
	// Older caches omitted the filename for the fixed-name portable installer.
	if meta.Release.Archive == "" && release.Archive == releaseArchive {
		meta.Release.Archive = releaseArchive
	}
	if err != nil || meta.Release != release {
		return false
	}
	if _, err = readyPayload(dir, meta); err != nil {
		return false
	}
	archive, err := readLocalFile(meta.archivePath(dir), 128<<20)
	if err != nil || digest(archive) != release.Digest {
		return false
	}
	// Releases saved by earlier installers kept the ZIP in the cache. Move it
	// to the Downloads folder.
	if meta.ArchivePath == "" {
		if path, err := s.saveToDownloads(release, archive); err == nil {
			meta.ArchivePath = path
			if encoded, err := json.Marshal(meta); err == nil && writeCacheFile(filepath.Join(dir, "release.json"), encoded) == nil {
				_ = os.Remove(filepath.Join(dir, meta.Release.archiveName()))
			}
		}
	}
	now := time.Now()
	return os.Chtimes(filepath.Join(dir, "release.json"), now, now) == nil
}

// downloadName is the release ZIP's file name in the Downloads folder. It
// names the release, also when the published file name does not.
func (o releaseOption) downloadName() string {
	name := o.archiveName()
	if strings.HasPrefix(name, "SupraLink-"+o.Tag+"-") {
		return name
	}
	rest := strings.TrimPrefix(name, "SupraLink-")
	if releaseArchives(o.Tag)[0] != dashboardArchive { // The tag is safe in a file name.
		return "SupraLink-" + o.Tag + "-" + rest
	}
	return "SupraLink-release-" + o.ID + "-" + rest
}

// saveToDownloads saves a verified release ZIP in the Downloads folder, as a
// browser would, and returns its path. A file of the same name is reused if it
// is the same ZIP, and kept if it is not.
func (s *offlineStore) saveToDownloads(release releaseOption, archive []byte) (string, error) {
	if s.folder == "" {
		return "", errors.New("no Downloads folder")
	}
	if err := os.MkdirAll(s.folder, 0755); err != nil {
		return "", err
	}
	name := release.downloadName()
	ext := filepath.Ext(name)
	base := strings.TrimSuffix(name, ext)
	var staged string
	for n := 0; n < 100; n++ {
		path := filepath.Join(s.folder, name)
		if n > 0 {
			path = filepath.Join(s.folder, fmt.Sprintf("%s (%d)%s", base, n, ext))
		}
		if _, err := os.Lstat(path); errors.Is(err, fs.ErrNotExist) {
			if staged == "" {
				part, err := os.CreateTemp(s.folder, "."+base+"-*.part")
				if err != nil {
					return "", err
				}
				staged = part.Name()
				defer os.Remove(staged)
				_, err = part.Write(archive)
				if err = errors.Join(err, part.Close()); err != nil {
					return "", err
				}
			}
			// Another saver can claim the name after Lstat. Never replace its file.
			if err := publishDownload(staged, path); err == nil {
				return path, nil
			} else if !errors.Is(err, fs.ErrExist) {
				return "", err
			}
		}
		if existing, err := readLocalFile(path, 128<<20); err == nil && digest(existing) == release.Digest {
			return path, nil
		}
	}
	return "", errors.New("the Downloads folder has too many files with this release's name")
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
	payload, err := readDashboardArchive(archive, dashboardFiles, release.archiveName())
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
	dest := filepath.Join(dir, filepath.FromSlash(dashboardPayload))
	if err = os.MkdirAll(dest, 0700); err != nil {
		return err
	}
	meta := preparedRelease{Release: release, Files: map[string]string{}}
	for path, file := range payload {
		name := filepath.Base(path)
		data := file.Data
		if err = os.WriteFile(filepath.Join(dest, name), data, 0600); err != nil {
			return err
		}
		meta.Files[name] = digest(data)
	}
	if meta.ArchivePath, err = s.saveToDownloads(release, archive); err != nil {
		// Keep the ZIP with the prepared files if the Downloads folder cannot take it.
		if err = os.WriteFile(filepath.Join(dir, meta.Release.archiveName()), archive, 0600); err != nil {
			return err
		}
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

func checkCachedWidgetDB(files fstest.MapFS) error {
	declared, err := manifestUsesWidgetDB(files[dashboardPayload+"SupraLink.manifest"].Data)
	if err != nil {
		return err
	}
	if _, included := files[dashboardPayload+widgetDB]; declared != included {
		return fmt.Errorf("dashboard manifest and cached %s disagree", widgetDB)
	}
	return nil
}

func readDashboardArchive(archive []byte, names []string, archiveName string) (fstest.MapFS, error) {
	z, err := zip.NewReader(bytes.NewReader(archive), int64(len(archive)))
	if err != nil {
		return nil, err
	}
	root := "SupraLink"
	if archiveName != dashboardArchive && archiveName != releaseArchive {
		root = strings.TrimSuffix(archiveName, ".zip")
	}
	var legacy []byte
	if _, err := fs.Stat(z, root+"/payload"); errors.Is(err, fs.ErrNotExist) {
		// Early vehicle-specific releases used a different top-level folder.
		legacy, err = readZipFile(z, "SupraLink/x64/SupraLinkInstaller.exe", 64<<20)
		if errors.Is(err, fs.ErrNotExist) {
			legacy, err = readZipFile(z, "SupraLink-T24081I/x64/SupraLinkInstaller.exe", 64<<20)
		}
		if err != nil {
			return nil, err
		}
	}
	if legacy == nil {
		if _, err := fs.Stat(z, root+"/"+strings.TrimSuffix(dashboardPayload, "/")); errors.Is(err, fs.ErrNotExist) {
			return nil, errors.New("this release installs SupraLink in the BoostDeck folder; choose a release with its own SupraLink folder")
		}
	}
	files := make(fstest.MapFS, len(names))
	for index := 0; index < len(names); index++ {
		name := names[index]
		path := dashboardPayload + name
		var data []byte
		if legacy == nil {
			data, err = readZipFile(z, root+"/"+path, 32<<20)
		} else {
			data, err = legacyEmbeddedFile(legacy, path)
		}
		if err != nil {
			return nil, err
		}
		if len(data) == 0 {
			return nil, fmt.Errorf("empty dashboard file %s", name)
		}
		files[path] = &fstest.MapFile{Data: data}
		if name == "SupraLink.manifest" {
			usesWidgetDB, err := manifestUsesWidgetDB(data)
			if err != nil {
				return nil, err
			}
			if usesWidgetDB {
				names = append(slices.Clone(names), widgetDB)
			}
		}
	}
	return files, nil
}

func readZipFile(z *zip.Reader, name string, limit int64) ([]byte, error) {
	f, err := z.Open(name)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	return limitedRead(f, limit)
}
