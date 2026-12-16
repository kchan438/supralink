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
	"io/fs"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func offlineFixtureContent(name, prefix string) string {
	if name == "SupraLink.manifest" {
		if prefix == "downloaded " {
			return "<plugin><config><parameters><WidgetDBFile>{pluginDir}/SupraLink_ALL_Widgets.zip</WidgetDBFile></parameters></config></plugin>"
		}
		return "<plugin><config><parameters/></config></plugin>"
	}
	return prefix + name
}

func TestOfflineReleaseAndChart(t *testing.T) {
	t.Run("legacy", func(t *testing.T) { exerciseOfflineRelease(t, dashboardArchive, "SupraLink") })
	t.Run("versioned", func(t *testing.T) {
		exerciseOfflineRelease(t, "SupraLink-v1-T24081I-Dashboard.zip", "SupraLink-v1-T24081I-Dashboard")
	})
	t.Run("versioned portable", func(t *testing.T) {
		exerciseOfflineRelease(t, "SupraLink-v1-T24081I-Installer-Windows.zip", "SupraLink-v1-T24081I-Installer-Windows")
	})
}

func exerciseOfflineRelease(t *testing.T, assetName, archiveRoot string) {
	names := append(append([]string(nil), dashboardFiles...), "SupraLink_ALL_Widgets.zip")
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	for _, name := range names {
		w, err := z.Create(archiveRoot + "/" + dashboardPayload + name)
		if err != nil {
			t.Fatal(err)
		}
		fmt.Fprint(w, offlineFixtureContent(name, "downloaded "))
	}
	if err := z.Close(); err != nil {
		t.Fatal(err)
	}
	chart := bytes.ReplaceAll(compatibilityData, []byte("NBTevo_K17052I"), []byte("NBTevo_Z24000I"))
	archive := buf.Bytes()
	goodDigest := digest(archive)
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Header.Get("Authorization") != "" {
			t.Error("public release requests must be anonymous")
			w.WriteHeader(http.StatusForbidden)
			return
		}
		switch r.URL.Path {
		case "/releases":
			fmt.Fprintf(w, `[{"tag_name":"v1-beta","prerelease":true,"assets":[{"id":2,"name":%q,"digest":"sha256:%s"}]},{"tag_name":"v1","assets":[{"id":1,"name":%q,"digest":"sha256:%s"},{"id":7,"name":%q,"digest":"sha256:%s"}]}]`, releaseArchive, goodDigest, assetName, goodDigest, releaseArchive, goodDigest)
		case "/contents/installer/compatibility-registry.json":
			w.Write(chart)
		case "/releases/assets/1", "/releases/assets/2":
			w.Write(archive)
		default:
			http.NotFound(w, r)
		}
	}))
	defer server.Close()
	store := offlineStore{root: t.TempDir(), api: server.URL, client: server.Client()}
	ctx := context.Background()
	if err := store.refreshReleases(ctx); err != nil {
		t.Fatal(err)
	}
	if len(store.releases) != 2 || store.releases[0].Tag != "v1" {
		t.Fatal(store.releases)
	}
	if err := store.download(ctx, "1"); err != nil {
		t.Fatal(err)
	}
	if got := store.view("").ChartDigest; got != digest(compatibilityData) {
		t.Fatal("bundled chart digest", got)
	}
	if err := store.refreshChart(ctx); err != nil {
		t.Fatal(err)
	}
	chartDigest := digest(chart)
	chart = []byte(`{"schema_version":1,"reference_profiles":{"invalid":{"core":"invalid"}}}`)
	if err := store.refreshChart(ctx); err == nil {
		t.Fatal("accepted invalid chart")
	}
	archive = []byte("interrupted download")
	if err := store.download(ctx, "2"); err == nil {
		t.Fatal("accepted wrong digest")
	}
	// Simulate a new process with no network.
	server.Close()
	offline := offlineStore{root: store.root}
	// The previous copy is usable if the installer closed between renames.
	parent := filepath.Join(store.root, "releases")
	if err := os.Rename(filepath.Join(parent, "1"), filepath.Join(parent, backupPrefix+"1")); err != nil {
		t.Fatal(err)
	}
	view := offline.view("")
	if view.ChartDigest != chartDigest || len(view.Saved) != 1 || filepath.Base(view.Saved[0].ArchivePath) != assetName || view.PreferredID != "1" || !strings.HasPrefix(view.Chart, "Saved ") {
		t.Fatal(view)
	}
	b, err := offline.build("1")
	if err != nil || b.release != "v1" {
		t.Fatal(b.release, err)
	}
	if _, ok := b.registry.pairs["NBTevo_Z24000I"]; !ok {
		t.Fatal("downloaded profile absent")
	}
	if _, ok := profiles["NBTevo_Z24000I"]; ok {
		t.Fatal("download changed install approvals")
	}
	for _, name := range names {
		data, err := fs.ReadFile(b.source, dashboardPayload+name)
		if err != nil || string(data) != offlineFixtureContent(name, "downloaded ") {
			t.Fatal(name, err)
		}
	}
	// Previous installers retained the verified release ZIP but only cached
	// the five files they knew. Upgrade that cache without a network request.
	oldMeta, cacheDir, err := offline.saved("1")
	if err != nil {
		t.Fatal(err)
	}
	delete(oldMeta.Files, "SupraLink_ALL_Widgets.zip")
	legacyMeta, err := json.Marshal(oldMeta)
	if err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(cacheDir, "release.json"), legacyMeta, 0600); err != nil {
		t.Fatal(err)
	}
	savedAt := time.Unix(1700000000, 0)
	if err := os.Chtimes(filepath.Join(cacheDir, "release.json"), savedAt, savedAt); err != nil {
		t.Fatal(err)
	}
	if err := os.Remove(filepath.Join(cacheDir, "payload", "SupraLink", "SupraLink_ALL_Widgets.zip")); err != nil {
		t.Fatal(err)
	}
	if _, err := offline.build("1"); err != nil {
		t.Fatalf("could not upgrade five-file cache of a widget release: %v", err)
	}
	if info, err := os.Stat(filepath.Join(cacheDir, "release.json")); err != nil || !info.ModTime().Equal(savedAt) {
		t.Fatal("migration changed the release's original saved date", err)
	}
	upgraded, _, err := offline.saved("1")
	if err != nil || upgraded.Files["SupraLink_ALL_Widgets.zip"] != digest([]byte(offlineFixtureContent("SupraLink_ALL_Widgets.zip", "downloaded "))) {
		t.Fatal("widget digest missing from upgraded offline cache", err)
	}
	archivePath := view.Saved[0].ArchivePath
	if err := os.Remove(archivePath); err != nil {
		t.Fatal(err)
	}
	if v := offline.view(""); len(v.Saved) != 1 || v.PreferredID != "1" || v.Saved[0].ArchivePath != "" || v.Message != "" {
		t.Fatalf("verified payload without archive should stay ready: %+v", v)
	}
	if _, err := offline.build("1"); err != nil {
		t.Fatal("verified payload without archive should install", err)
	}
	if err := os.WriteFile(archivePath, buf.Bytes(), 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := offline.build("2"); err == nil {
		t.Fatal("used partial release")
	}
	if _, err := offline.build("../1"); err == nil {
		t.Fatal("accepted path selector")
	}
	if err := os.WriteFile(filepath.Join(store.root, "releases", "1", "payload", "SupraLink", dashboardFiles[0]), []byte("changed"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.Remove(filepath.Join(store.root, "releases", "1", "payload", "SupraLink", "SupraLink_ALL_Widgets.zip")); err != nil {
		t.Fatal(err)
	}
	if view := offline.view(""); len(view.Saved) != 1 || view.PreferredID != "1" {
		t.Fatalf("failed to repair offline: %+v", view)
	}
	repaired, err := offline.build("1")
	if err != nil {
		t.Fatal(err)
	}
	for _, name := range names {
		got, err := os.ReadFile(filepath.Join(store.root, "releases", "1", "payload", "SupraLink", name))
		if err != nil || string(got) != offlineFixtureContent(name, "downloaded ") {
			t.Fatalf("repair %s: %v", name, err)
		}
	}
	dir := filepath.Join(store.root, "releases", "1")
	if err := os.WriteFile(filepath.Join(dir, assetName), []byte("damaged ZIP"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.Remove(filepath.Join(dir, "payload", "SupraLink", dashboardFiles[0])); err != nil {
		t.Fatal(err)
	}
	if view := offline.view(""); len(view.Saved) != 0 || view.PreferredID != "" || !strings.Contains(view.Message, "v1") {
		t.Fatalf("unusable release shown as ready: %+v", view)
	}
	if _, err := offline.build("1"); err == nil {
		t.Fatal("used damaged ZIP for repair")
	}
	// A concurrent cache repair or loss after verification cannot change a running install.
	data, err := fs.ReadFile(repaired.source, dashboardPayload+dashboardFiles[0])
	if err != nil || string(data) != offlineFixtureContent(dashboardFiles[0], "downloaded ") {
		t.Fatal("verified build changed on disk", err)
	}
}

func TestConcurrentDownloadsKeepEveryArchive(t *testing.T) {
	store := offlineStore{folder: t.TempDir()}
	const writers = 12
	start := make(chan struct{})
	done := make(chan struct{}, writers)
	for i := range writers {
		go func() {
			defer func() { done <- struct{}{} }()
			archive := bytes.Repeat([]byte{byte(i)}, 256<<10)
			release := releaseOption{ID: "1", Tag: "v1", Digest: digest(archive)}
			<-start
			if _, err := store.saveToDownloads(release, archive); err != nil {
				t.Error(err)
			}
		}()
	}
	close(start)
	for range writers {
		<-done
	}
	entries, err := os.ReadDir(store.folder)
	if err != nil || len(entries) != writers {
		t.Fatalf("expected %d distinct files, got %d: %v", writers, len(entries), err)
	}
	seen := map[byte]bool{}
	for _, entry := range entries {
		data, err := os.ReadFile(filepath.Join(store.folder, entry.Name()))
		if err != nil || len(data) != 256<<10 || seen[data[0]] || !bytes.Equal(data, bytes.Repeat(data[:1], len(data))) {
			t.Fatalf("duplicate or incomplete download %s: %v", entry.Name(), err)
		}
		seen[data[0]] = true
	}
}

func TestDownloadedReleasesAreSavedInTheDownloadsFolder(t *testing.T) {
	const asset = "SupraLink-v1-T24081I-Dashboard.zip"
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	for _, name := range dashboardFiles {
		w, err := z.Create(strings.TrimSuffix(asset, ".zip") + "/" + dashboardPayload + name)
		if err != nil {
			t.Fatal(err)
		}
		fmt.Fprint(w, offlineFixtureContent(name, "released "))
	}
	if err := z.Close(); err != nil {
		t.Fatal(err)
	}
	archive := buf.Bytes()
	requests := 0
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path != "/releases/assets/1" {
			http.NotFound(w, r)
			return
		}
		requests++
		w.Write(archive)
	}))
	defer srv.Close()
	release := releaseOption{ID: "1", Tag: "v1", Digest: digest(archive), Archive: asset}
	folder := filepath.Join(t.TempDir(), "Downloads")
	store := offlineStore{root: t.TempDir(), folder: folder, api: srv.URL, client: srv.Client(), releases: []releaseOption{release}}
	ctx := context.Background()
	// A different file with the release's name stays untouched, as in a browser.
	if err := os.MkdirAll(folder, 0755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(folder, asset), []byte("another file"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := store.download(ctx, "1"); err != nil {
		t.Fatal(err)
	}
	saved := filepath.Join(folder, "SupraLink-v1-T24081I-Dashboard (1).zip")
	if v := store.view(""); len(v.Saved) != 1 || v.Saved[0].ArchivePath != saved {
		t.Fatalf("%+v", v)
	}
	if data, err := os.ReadFile(saved); err != nil || !bytes.Equal(data, archive) {
		t.Fatal("release ZIP not in the Downloads folder", err)
	}
	if data, _ := os.ReadFile(filepath.Join(folder, asset)); string(data) != "another file" {
		t.Fatal("overwrote a file in the Downloads folder")
	}
	if _, err := os.Stat(filepath.Join(store.root, "releases", "1", asset)); !errors.Is(err, fs.ErrNotExist) {
		t.Fatal("the cache keeps a second copy of the ZIP", err)
	}
	// Downloading again reuses the saved ZIP and leaves no partial files.
	if err := store.download(ctx, "1"); err != nil || requests != 1 {
		t.Fatal(requests, err)
	}
	if entries, _ := os.ReadDir(folder); len(entries) != 2 {
		t.Fatal(entries)
	}
	// The saved ZIP repairs damaged prepared files.
	if err := os.Remove(filepath.Join(store.root, "releases", "1", "payload", "SupraLink", "libSupraLink.so")); err != nil {
		t.Fatal(err)
	}
	if _, err := store.build("1"); err != nil {
		t.Fatal("could not repair from the ZIP in the Downloads folder", err)
	}
	// Without the ZIP the verified release still installs, and downloading
	// it again puts the ZIP back.
	if err := os.Remove(saved); err != nil {
		t.Fatal(err)
	}
	if v := store.view(""); len(v.Saved) != 1 || v.Saved[0].ArchivePath != "" {
		t.Fatalf("%+v", v)
	}
	if _, err := store.build("1"); err != nil {
		t.Fatal(err)
	}
	if err := store.download(ctx, "1"); err != nil || requests != 2 {
		t.Fatal(requests, err)
	}
	if _, err := os.Stat(saved); err != nil {
		t.Fatal(err)
	}

	// Earlier installers kept the ZIP in the cache. Downloading such a release
	// again moves its ZIP to the Downloads folder without a new request.
	earlier := offlineStore{root: t.TempDir(), api: srv.URL, client: srv.Client(), releases: []releaseOption{release}}
	if err := earlier.download(ctx, "1"); err != nil || requests != 3 {
		t.Fatal(requests, err)
	}
	cached := filepath.Join(earlier.root, "releases", "1", asset)
	if v := earlier.view(""); len(v.Saved) != 1 || v.Saved[0].ArchivePath != cached {
		t.Fatalf("%+v", v)
	}
	earlier.folder = filepath.Join(t.TempDir(), "Downloads")
	if err := earlier.download(ctx, "1"); err != nil || requests != 3 {
		t.Fatal(requests, err)
	}
	moved := filepath.Join(earlier.folder, asset)
	if v := earlier.view(""); len(v.Saved) != 1 || v.Saved[0].ArchivePath != moved {
		t.Fatalf("%+v", v)
	}
	if _, err := os.Stat(cached); !errors.Is(err, fs.ErrNotExist) {
		t.Fatal("the cache keeps the moved ZIP", err)
	}

	// A Downloads folder that cannot be used keeps the ZIP in the cache.
	blocked := filepath.Join(t.TempDir(), "file")
	if err := os.WriteFile(blocked, nil, 0600); err != nil {
		t.Fatal(err)
	}
	fallback := offlineStore{root: t.TempDir(), folder: blocked, api: srv.URL, client: srv.Client(), releases: []releaseOption{release}}
	if err := fallback.download(ctx, "1"); err != nil {
		t.Fatal(err)
	}
	if v := fallback.view(""); len(v.Saved) != 1 || v.Saved[0].ArchivePath != filepath.Join(fallback.root, "releases", "1", asset) {
		t.Fatalf("%+v", v)
	}
}

func TestDownloadNamesNameTheRelease(t *testing.T) {
	for _, c := range []struct {
		release releaseOption
		want    string
	}{
		{releaseOption{ID: "1", Tag: "v1", Archive: "SupraLink-v1-T24081I-Dashboard.zip"}, "SupraLink-v1-T24081I-Dashboard.zip"},
		{releaseOption{ID: "5", Tag: "v0.1.0-beta.5", Archive: dashboardArchive}, "SupraLink-v0.1.0-beta.5-Dashboard.zip"},
		{releaseOption{ID: "4", Tag: "v0.1.0-beta.4"}, "SupraLink-v0.1.0-beta.4-Installer-T24081I-Fullscreen-Windows.zip"},
		{releaseOption{ID: "9", Tag: "../odd tag", Archive: dashboardArchive}, "SupraLink-release-9-Dashboard.zip"},
	} {
		if got := c.release.downloadName(); got != c.want {
			t.Errorf("%+v: %s", c.release, got)
		}
	}
}

func TestDownloadRequiresDeclaredWidgetDB(t *testing.T) {
	for _, path := range []string{"{pluginDir}/SupraLink_ALL_Widgets.zip", "{pluginDir}/unexpected.zip"} {
		t.Run(filepath.Base(path), func(t *testing.T) {
			var buf bytes.Buffer
			z := zip.NewWriter(&buf)
			for _, name := range dashboardFiles {
				w, err := z.Create("SupraLink/payload/SupraLink/" + name)
				if err != nil {
					t.Fatal(err)
				}
				if name == "SupraLink.manifest" {
					fmt.Fprintf(w, "<plugin><config><parameters><WidgetDBFile>%s</WidgetDBFile></parameters></config></plugin>", path)
				} else {
					fmt.Fprint(w, name)
				}
			}
			if err := z.Close(); err != nil {
				t.Fatal(err)
			}
			if _, err := readDashboardArchive(buf.Bytes(), dashboardFiles, dashboardArchive); err == nil {
				t.Fatalf("accepted incomplete or unsupported widget database %q", path)
			}
		})
	}
}

func TestLegacyDownloadExtractsVerifiedDashboard(t *testing.T) {
	// The older Factory Tires layout adds T24081I to the ZIP's root directory.
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	w, err := z.Create("SupraLink-T24081I/x64/SupraLinkInstaller.exe")
	if err != nil {
		t.Fatal(err)
	}
	if _, err = w.Write(legacyFixture(t, dashboardFiles)); err != nil {
		t.Fatal(err)
	}
	if err = z.Close(); err != nil {
		t.Fatal(err)
	}
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.URL.Path == "/releases" {
			fmt.Fprintf(w, `[{"tag_name":"v3","assets":[{"id":3,"name":%q,"digest":"sha256:%s"}]}]`, releaseArchive, digest(buf.Bytes()))
			return
		}
		if r.URL.Path == "/releases/assets/3" {
			w.Write(buf.Bytes())
			return
		}
		t.Errorf("unexpected request while extracting legacy ZIP: %s", r.URL.Path)
		http.NotFound(w, r)
	}))
	defer srv.Close()
	store := offlineStore{root: t.TempDir(), api: srv.URL, client: srv.Client(), releases: []releaseOption{{ID: "3", Tag: "v3", Digest: digest(buf.Bytes())}}}
	if err := store.download(context.Background(), "3"); err != nil {
		t.Fatal(err)
	}
	data, err := os.ReadFile(filepath.Join(store.root, "releases", "3", releaseArchive))
	if err != nil || !bytes.Equal(data, buf.Bytes()) {
		t.Fatal("installer ZIP not preserved", err)
	}
	// The original installer omitted Archive when it saved a portable release.
	if err := store.refreshReleases(context.Background()); err != nil {
		t.Fatal(err)
	}
	srv.Close()
	if err := store.download(context.Background(), "3"); err != nil {
		t.Fatal("existing portable download could not be reused offline after refresh", err)
	}
	dir := filepath.Join(store.root, "releases", "3", "payload", "SupraLink")
	if err := os.RemoveAll(dir); err != nil {
		t.Fatal(err)
	}
	offline := offlineStore{root: store.root}
	if v := offline.view(""); len(v.Saved) != 1 || v.PreferredID != "3" {
		t.Fatalf("legacy ZIP failed offline repair: %+v", v)
	}
	for _, name := range dashboardFiles {
		got, err := os.ReadFile(filepath.Join(dir, name))
		if err != nil || string(got) != offlineFixtureContent(name, "released ") {
			t.Fatalf("legacy repair %s: %v", name, err)
		}
	}
	view, err := json.Marshal(store.view(""))
	if err != nil || bytes.Contains(view, []byte("Bearer")) {
		t.Fatal("invalid offline library")
	}
}

func TestNewestReleaseIsTheHighestReleaseNumber(t *testing.T) {
	store := func(releases string) *offlineStore {
		srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
			if r.URL.Path != "/releases" {
				http.NotFound(w, r)
				return
			}
			fmt.Fprint(w, releases)
		}))
		t.Cleanup(srv.Close)
		return &offlineStore{root: t.TempDir(), api: srv.URL, client: srv.Client()}
	}
	sum := "sha256:" + strings.Repeat("a", 64)
	// Drafts and releases without a SupraLink archive do not count. A beta with
	// a higher release number is newer than a stable release, although the
	// list shows stable releases first. newest_test.go covers GitHub's order.
	s := store(fmt.Sprintf(`[{"tag_name":"v4","draft":true,"assets":[{"id":40,"name":"SupraLink-v4-T24081I-Dashboard.zip","digest":%q}]},`+
		`{"tag_name":"v3","assets":[{"id":30,"name":"notes.txt","digest":%q}]},`+
		`{"tag_name":"v1","published_at":"2026-12-01T00:00:00Z","assets":[{"id":10,"name":%q,"digest":%q}]},`+
		`{"tag_name":"v2-beta","published_at":"2026-12-05T00:00:00Z","prerelease":true,"assets":[{"id":20,"name":"SupraLink-v2-beta-T24081I-Dashboard.zip","digest":%q}]},`+
		`{"tag_name":"v1.1","published_at":"2026-12-07T00:00:00Z","assets":[{"id":11,"name":%q,"digest":%q}]}]`, sum, sum, dashboardArchive, sum, sum, dashboardArchive, sum))
	newest, err := s.newestRelease(context.Background())
	if err != nil || newest.ID != "20" || newest.Tag != "v2-beta" || newest.Archive != "SupraLink-v2-beta-T24081I-Dashboard.zip" {
		t.Fatal(newest, err)
	}
	if len(s.releases) != 3 || s.releases[0].Tag != "v1" || s.releases[1].Tag != "v1.1" {
		t.Fatal("the release list order changed", s.releases)
	}
	// Without version numbers, publication time wins over API order.
	unnumbered := store(fmt.Sprintf(`[{"tag_name":"older","published_at":"2026-12-01T00:00:00Z","assets":[{"id":30,"name":%q,"digest":%q}]},`+
		`{"tag_name":"recent","published_at":"2026-12-05T00:00:00Z","assets":[{"id":31,"name":%q,"digest":%q}]}]`, dashboardArchive, sum, dashboardArchive, sum))
	if got, err := unnumbered.newestRelease(context.Background()); err != nil || got.ID != "31" {
		t.Fatal("unnumbered release selection", got, err)
	}
	if _, err := store(`[]`).newestRelease(context.Background()); err == nil || !strings.Contains(err.Error(), "No published") {
		t.Fatal("an empty release list must not select a release", err)
	}
}

func TestLegacyDownloadRejectsMissingFile(t *testing.T) {
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	w, err := z.Create("SupraLink/x64/SupraLinkInstaller.exe")
	if err != nil {
		t.Fatal(err)
	}
	if _, err = w.Write(legacyFixture(t, dashboardFiles[:len(dashboardFiles)-1])); err != nil {
		t.Fatal(err)
	}
	if err = z.Close(); err != nil {
		t.Fatal(err)
	}
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Write(buf.Bytes())
	}))
	defer srv.Close()
	store := offlineStore{root: t.TempDir(), api: srv.URL, client: srv.Client(), releases: []releaseOption{{ID: "3", Tag: "v3", Digest: digest(buf.Bytes())}}}
	if err := store.download(context.Background(), "3"); err == nil || !strings.Contains(err.Error(), "libSupraLink.so") {
		t.Fatalf("missing embedded file: %v", err)
	}
	if view := store.view(""); len(view.Saved) != 0 {
		t.Fatalf("partial cache visible: %+v", view)
	}
}

func TestDownloadRejectsReleaseForTheBoostDeckFolder(t *testing.T) {
	// Releases before SupraLink had its own folder carried payload/BoostDeck.
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	for _, name := range []string{"BoostDeck.manifest", "BoostDeck.xml", "libBoostDeck.so"} {
		w, err := z.Create("SupraLink/payload/BoostDeck/" + name)
		if err != nil {
			t.Fatal(err)
		}
		fmt.Fprint(w, "old "+name)
	}
	if err := z.Close(); err != nil {
		t.Fatal(err)
	}
	if _, err := readDashboardArchive(buf.Bytes(), dashboardFiles, dashboardArchive); err == nil || !strings.Contains(err.Error(), "BoostDeck folder") {
		t.Fatalf("accepted a release for the BoostDeck folder: %v", err)
	}
}

func TestBundledBuildDoesNotWaitForSavedReleaseRepair(t *testing.T) {
	developerModeOn(t) // The test build bundles a custom dashboard.
	store := offlineStore{root: t.TempDir()}
	store.cache.Lock()
	defer store.cache.Unlock()
	done := make(chan error, 1)
	go func() {
		_, err := store.build("")
		done <- err
	}()
	select {
	case err := <-done:
		if err != nil {
			t.Fatal(err)
		}
	case <-time.After(time.Second):
		t.Fatal("bundled build blocked by saved release cache")
	}
}

// A tiny x64 PE/COFF image with the string records and bytes used by Go embed.FS.
func legacyFixture(t *testing.T, names []string) []byte {
	t.Helper()
	const sectionOffset = 512
	const sectionSize = 2048
	const rva = 0x1000
	const base = 0x140000000
	const sectionVA = base + rva
	section := make([]byte, sectionSize)
	next := 48 * len(names)
	for i, name := range names {
		path := dashboardPayload + name
		data := offlineFixtureContent(name, "released ")
		rec := section[i*48:]
		binary.LittleEndian.PutUint64(rec, uint64(sectionVA+next))
		binary.LittleEndian.PutUint64(rec[8:], uint64(len(path)))
		next += copy(section[next:], path)
		binary.LittleEndian.PutUint64(rec[16:], uint64(sectionVA+next))
		binary.LittleEndian.PutUint64(rec[24:], uint64(len(data)))
		next += copy(section[next:], data)
	}
	var headers bytes.Buffer
	dos := make([]byte, 64)
	copy(dos, "MZ")
	binary.LittleEndian.PutUint32(dos[60:], 64)
	headers.Write(dos)
	headers.WriteString("PE\x00\x00")
	optional := pe.OptionalHeader64{Magic: 0x20b, ImageBase: base, NumberOfRvaAndSizes: 16}
	write := func(v any) {
		t.Helper()
		if err := binary.Write(&headers, binary.LittleEndian, v); err != nil {
			t.Fatal(err)
		}
	}
	write(pe.FileHeader{Machine: pe.IMAGE_FILE_MACHINE_AMD64, NumberOfSections: 1, SizeOfOptionalHeader: uint16(binary.Size(optional))})
	write(optional)
	sectionHeader := pe.SectionHeader32{VirtualAddress: rva, VirtualSize: sectionSize, SizeOfRawData: sectionSize, PointerToRawData: sectionOffset}
	copy(sectionHeader.Name[:], ".rdata")
	write(sectionHeader)
	exe := make([]byte, sectionOffset+sectionSize)
	copy(exe, headers.Bytes())
	copy(exe[sectionOffset:], section)
	return exe
}
