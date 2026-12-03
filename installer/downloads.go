package main

import (
	"archive/zip"
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"slices"
	"sort"
	"strconv"
	"strings"
	"time"
)

const releaseArchive = "SupraLink-Installer-T24081I-Fullscreen-Windows.zip"
const dashboardArchive = "SupraLink-Dashboard.zip"
const githubRepoAPI = "https://api.github.com/repos/kchan438/supralink"

var dashboardFiles = []string{"BoostDeck.manifest", "BoostDeck.xml", "BoostDeck_ALL_Images.zip", "boostdeck-collector-qnx", "libBoostDeck.so"}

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
	root, api string
	client    *http.Client
	releases  []releaseOption
}
type savedRelease struct {
	releaseOption
	ArchivePath string
}

type offlineView struct {
	Releases                []releaseOption
	Saved                   []savedRelease
	Chart, Message          string
	ChartResult, ChartError string
	PreferredID             string
}

func (s *offlineStore) get(ctx context.Context, endpoint, accept, token string, limit int64) ([]byte, error) {
	req, err := http.NewRequestWithContext(ctx, "GET", s.api+endpoint, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Accept", accept)
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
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

func (s *offlineStore) refreshReleases(ctx context.Context, token string) error {
	var options []releaseOption
	for page := 1; ; page++ {
		data, err := s.get(ctx, fmt.Sprintf("/releases?per_page=100&page=%d", page), "application/vnd.github+json", token, 8<<20)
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
	s.releases = options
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

func (s *offlineStore) refreshChart(ctx context.Context, token string) error {
	data, err := s.get(ctx, "/contents/installer/compatibility-registry.json", "application/vnd.github.raw", token, 2<<20)
	if err != nil {
		return err
	}
	if _, err = parseCompatibilityRegistry(data); err != nil {
		return err
	}
	if err = os.MkdirAll(s.root, 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(s.root, ".chart-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	_, err = f.Write(data)
	closeErr := f.Close()
	if err != nil {
		return err
	}
	if closeErr != nil {
		return closeErr
	}
	return os.Rename(f.Name(), s.chartPath())
}

func (s *offlineStore) registry() (firmwareRegistry, string) {
	if info, err := os.Stat(s.chartPath()); err == nil && info.Size() <= 2<<20 {
		if data, err := os.ReadFile(s.chartPath()); err == nil {
			if r, err := parseCompatibilityRegistry(data); err == nil {
				return r, "Saved " + info.ModTime().Local().Format("2006-01-02 15:04 MST")
			}
		}
		return compatibilityRegistry, "Bundled chart (saved chart unreadable)"
	}
	return compatibilityRegistry, "Bundled chart"
}

func (s *offlineStore) saved(id string) (preparedRelease, string, error) {
	n, err := strconv.ParseInt(id, 10, 64)
	if err != nil || n <= 0 || strconv.FormatInt(n, 10) != id {
		return preparedRelease{}, "", errors.New("invalid download selection")
	}
	dir := filepath.Join(s.root, "releases", id)
	data, err := os.ReadFile(filepath.Join(dir, "release.json"))
	var meta preparedRelease
	if err != nil || json.Unmarshal(data, &meta) != nil || meta.Release.ID != id || !sha256Text.MatchString(meta.Release.Digest) {
		return preparedRelease{}, "", errors.New("download this release before going offline")
	}
	return meta, dir, nil
}

func (s *offlineStore) view(message string) offlineView {
	_, chart := s.registry()
	v := offlineView{Releases: s.releases, Chart: chart, Message: message}
	dirs, _ := os.ReadDir(filepath.Join(s.root, "releases"))
	var recent time.Time
	for _, entry := range dirs {
		if meta, dir, err := s.saved(entry.Name()); err == nil {
			archive := filepath.Join(dir, meta.Release.archiveName())
			if info, err := os.Stat(archive); err != nil || !info.Mode().IsRegular() || info.Size() == 0 {
				continue
			}
			v.Saved = append(v.Saved, savedRelease{meta.Release, archive})
			if info, err := os.Stat(filepath.Join(s.root, "releases", entry.Name(), "release.json")); err == nil && info.ModTime().After(recent) {
				recent, v.PreferredID = info.ModTime(), meta.Release.ID
			}
		}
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
	b.registry, _ = s.registry()
	if id == "" {
		return b, nil
	}
	meta, dir, err := s.saved(id)
	if err != nil {
		return b, err
	}
	source := os.DirFS(dir)
	for _, name := range dashboardFiles {
		data, err := fs.ReadFile(source, "payload/BoostDeck/"+name)
		if err != nil || len(data) == 0 || digest(data) != meta.Files[name] {
			return b, errors.New("the saved dashboard is damaged; download it again")
		}
	}
	b.release, b.source = meta.Release.Tag, source
	return b, nil
}

func (s *offlineStore) download(ctx context.Context, id, token string) error {
	index := slices.IndexFunc(s.releases, func(r releaseOption) bool { return r.ID == id })
	if index < 0 {
		return errors.New("refresh releases and select a published version")
	}
	release := s.releases[index]
	if meta, dir, err := s.saved(id); err == nil && meta.Release == release {
		if _, err = s.build(id); err == nil {
			archive, readErr := os.ReadFile(filepath.Join(dir, meta.Release.archiveName()))
			if readErr == nil && digest(archive) == release.Digest {
				now := time.Now()
				return os.Chtimes(filepath.Join(dir, "release.json"), now, now)
			}
		}
	}
	archive, err := s.get(ctx, "/releases/assets/"+id, "application/octet-stream", token, 128<<20)
	if err != nil {
		return err
	}
	if digest(archive) != release.Digest {
		return errors.New("release archive SHA-256 differs from GitHub; retry the download")
	}
	z, err := zip.NewReader(bytes.NewReader(archive), int64(len(archive)))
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
	dest := filepath.Join(dir, "payload", "BoostDeck")
	if err = os.MkdirAll(dest, 0700); err != nil {
		return err
	}
	// Earlier installers embed the dashboard in the executable. Use tagged files
	// only when each file is byte-for-byte present in the verified release.
	var legacyExe []byte
	if _, err := fs.Stat(z, "SupraLink/payload"); errors.Is(err, fs.ErrNotExist) {
		legacyExe, err = readZipFile(z, "SupraLink/x64/SupraLinkInstaller.exe", 64<<20)
		if err != nil {
			return err
		}
	}
	meta := preparedRelease{Release: release, Files: map[string]string{}}
	for _, name := range dashboardFiles {
		path := "payload/BoostDeck/" + name
		var data []byte
		if legacyExe == nil {
			data, err = readZipFile(z, "SupraLink/"+path, 32<<20)
		} else {
			data, err = s.get(ctx, "/contents/installer/"+path+"?ref="+url.QueryEscape(release.Tag), "application/vnd.github.raw", token, 32<<20)
			if err == nil && !bytes.Contains(legacyExe, data) {
				return fmt.Errorf("tagged %s differs from the published installer", name)
			}
		}
		if err != nil {
			return err
		}
		if len(data) == 0 {
			return fmt.Errorf("empty dashboard file %s", name)
		}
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
	final := filepath.Join(parent, release.ID)
	if err = os.Rename(dir, final); err == nil {
		return nil
	}
	if _, err := os.Stat(final); err != nil {
		return err
	}
	// Repair an existing damaged copy only after staging the full replacement.
	old := dir + "-old"
	if err = os.Rename(final, old); err != nil {
		return err
	}
	if err = os.Rename(dir, final); err != nil {
		return errors.Join(err, os.Rename(old, final))
	}
	return os.RemoveAll(old)
}

func readZipFile(z *zip.Reader, name string, limit int64) ([]byte, error) {
	f, err := z.Open(name)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	return limitedRead(f, limit)
}
