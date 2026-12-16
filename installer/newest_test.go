package main

import (
	"archive/zip"
	"bytes"
	"context"
	"errors"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"slices"
	"strings"
	"sync"
	"testing"
)

func TestReleaseNumbersCompareLikeSemanticVersions(t *testing.T) {
	ordered := []string{"v0.1.0-beta.1", "v0.1.0-beta.2", "v0.1.0-beta.9", "v0.1.0-beta.10", "v0.1.0-rc.1", "v0.1.0", "v0.1.1", "v0.2", "v1.0.0-alpha", "v1.0.0"}
	for i, a := range ordered {
		for j, b := range ordered {
			v, ok := parseVersion(a)
			w, ok2 := parseVersion(b)
			if !ok || !ok2 {
				t.Fatal("not a release number", a, b)
			}
			if got, want := compareVersions(v, w), compareInts(i, j); got != want {
				t.Errorf("compare %s %s = %d, want %d", a, b, got, want)
			}
		}
	}
	for _, tag := range []string{"", "v", "latest", "v1..2", "v1.x", "v1.0-", "v1.0-beta..1", "Local build (abc)"} {
		if _, ok := parseVersion(tag); ok {
			t.Errorf("%q read as a release number", tag)
		}
	}
	if !newerTag("v0.1.0-beta.8", "") || newerTag("latest", "") || newerTag("v0.1.0-beta.8", "v0.1.0-beta.8") {
		t.Error("newerTag")
	}
	if !current("v0.1.0-beta.8", "") || !current("v0.1.0-beta.9", "v0.1.0-beta.8") || current("v0.1.0-beta.7", "v0.1.0-beta.8") || current("latest", "v0.1.0-beta.8") {
		t.Error("current")
	}
}

// releaseFixture serves GitHub's release list and the dashboard ZIPs of the
// given tags. Asset IDs follow the order of tags.
type releaseFixture struct {
	mu       sync.Mutex
	list     string
	archives map[string][]byte
	entries  map[string]string
}

func newReleaseFixture(t *testing.T, tags ...string) (*releaseFixture, *offlineStore) {
	f := &releaseFixture{archives: map[string][]byte{}, entries: map[string]string{}}
	for i, tag := range tags {
		id := fmt.Sprint(i + 1)
		root := "SupraLink-" + tag + "-T24081I-Dashboard"
		var buf bytes.Buffer
		z := zip.NewWriter(&buf)
		for _, name := range append(append([]string(nil), dashboardFiles...), "SupraLink_ALL_Widgets.zip") {
			w, err := z.Create(root + "/" + dashboardPayload + name)
			if err != nil {
				t.Fatal(err)
			}
			fmt.Fprint(w, offlineFixtureContent(name, "downloaded "))
		}
		if err := z.Close(); err != nil {
			t.Fatal(err)
		}
		f.archives[id] = buf.Bytes()
		f.entries[tag] = fmt.Sprintf(`{"tag_name":%q,"prerelease":true,"assets":[{"id":%s,"name":%q,"digest":"sha256:%s"}]}`,
			tag, id, root+".zip", digest(buf.Bytes()))
	}
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		f.mu.Lock()
		defer f.mu.Unlock()
		if r.URL.Path == "/releases" {
			fmt.Fprint(w, f.list)
			return
		}
		if data, ok := f.archives[strings.TrimPrefix(r.URL.Path, "/releases/assets/")]; ok {
			w.Write(data)
			return
		}
		http.NotFound(w, r)
	}))
	t.Cleanup(srv.Close)
	return f, &offlineStore{root: t.TempDir(), api: srv.URL, client: srv.Client()}
}

// publish sets the release list in GitHub's order, most recently published first.
func (f *releaseFixture) publish(tags ...string) {
	f.mu.Lock()
	defer f.mu.Unlock()
	var entries []string
	for _, tag := range tags {
		entries = append(entries, f.entries[tag])
	}
	f.list = "[" + strings.Join(entries, ",") + "]"
}

func releaseIDs[T interface{ option() releaseOption }](items []T) []string {
	var ids []string
	for _, item := range items {
		if r := item.option(); !r.Local {
			ids = append(ids, r.ID)
		}
	}
	return ids
}

func (r releaseOption) option() releaseOption { return r }

func TestOnlyTheNewestReleaseInstalls(t *testing.T) {
	bundled := dashboardRelease
	t.Cleanup(func() { dashboardRelease = bundled })
	dashboardRelease = ""
	const beta7, beta8 = "v0.1.0-beta.7", "v0.1.0-beta.8"
	fixture, store := newReleaseFixture(t, beta7, beta8)
	ctx := context.Background()

	// GitHub lists beta.7 first, as after its notes were edited, but beta.8 is newer.
	// An older installer may have saved both.
	fixture.publish(beta7, beta8)
	newest, err := store.newestRelease(ctx)
	if err != nil || newest.Tag != beta8 {
		t.Fatal(newest, err)
	}
	for _, id := range []string{"1", "2"} {
		if err := store.download(ctx, id); err != nil {
			t.Fatal(id, err)
		}
	}
	expectOnlyNewest := func(s *offlineStore) {
		t.Helper()
		v := s.view("")
		// The preselected entry is the newest release or the most recently added local build.
		if v.Newest != beta8 || !slices.Equal(releaseIDs(v.Saved), []string{"2"}) || v.PreferredID == "1" {
			t.Fatalf("older release offered: %+v", v)
		}
		if _, err := s.build("1"); err == nil || !strings.Contains(err.Error(), beta7+" is not the newest release") {
			t.Fatalf("installed an older release: %v", err)
		}
		if b, err := s.build("2"); err != nil || b.release != beta8 {
			t.Fatal("newest release must install", err)
		}
	}
	if v := store.view(""); !slices.Equal(releaseIDs(v.Releases), []string{"2"}) {
		t.Fatalf("older release listed: %+v", v.Releases)
	}
	expectOnlyNewest(store)
	// At the car, without internet, the newest release of the last lookup still decides.
	offline := &offlineStore{root: store.root}
	expectOnlyNewest(offline)

	// A bundled release installs only when it is not older than the newest release.
	// A bundled custom build installs in developer mode only, like a local build.
	for tag, installs := range map[string]bool{beta7: false, beta8: true, "v0.1.0-beta.9": true, "local-0123456789ab": false, "": false} {
		dashboardRelease = tag
		_, err := offline.build("")
		if v := offline.view(""); (err == nil) != installs || v.BundledOutdated == installs {
			t.Fatalf("bundled %q: install error %v, view %+v", tag, err, v)
		}
		want := beta8 + " is newer"
		if !bundledIsRelease() {
			want = "developer mode only"
		}
		if !installs && !strings.Contains(err.Error(), want) {
			t.Fatal(err)
		}
	}
	developerModeOn(t)
	for _, tag := range []string{"local-0123456789ab", ""} {
		dashboardRelease = tag
		if _, err := offline.build(""); err != nil || offline.view("").BundledOutdated {
			t.Fatalf("bundled %q in developer mode: %v", tag, err)
		}
	}
	developer.Store(false)
	// An installer built before its release is published still installs the newest published one.
	dashboardRelease = "v0.1.0-beta.9"
	if _, err := offline.build("2"); err != nil {
		t.Fatal(err)
	}
	dashboardRelease = ""

	// Caches from installers before this rule have no record of the newest
	// release. The highest saved release number decides.
	if err := os.Remove(filepath.Join(store.root, newestFile)); err != nil {
		t.Fatal(err)
	}
	expectOnlyNewest(&offlineStore{root: store.root})

	// If beta.8 is withdrawn, beta.7 is the newest release again and installs.
	fixture.publish(beta7)
	if newest, err := store.newestRelease(ctx); err != nil || newest.Tag != beta7 {
		t.Fatal(newest, err)
	}
	if _, err := store.build("1"); err != nil {
		t.Fatal("the newest published release must install", err)
	}
	for _, s := range []*offlineStore{store, {root: store.root}} {
		if v := s.view(""); !slices.Equal(releaseIDs(v.Saved), []string{"1"}) || v.PreferredID != "1" {
			t.Errorf("withdrawn release offered: %+v", v)
		}
		if _, err := s.build("2"); err == nil {
			t.Error("withdrawn release still installs")
		}
	}
	// A replacement asset can carry the same version number.
	fixture.entries[beta7] = strings.Replace(fixture.entries[beta7], `"id":1`, `"id":3`, 1)
	fixture.publish(beta7)
	if err := store.refreshReleases(ctx); err != nil {
		t.Fatal(err)
	}
	if _, err := store.build("1"); err == nil {
		t.Error("replaced asset still installs")
	}
	fixture.publish()
	if err := store.refreshReleases(ctx); err != nil {
		t.Fatal(err)
	}
	if v := (&offlineStore{root: store.root}).view(""); len(v.Saved) != 0 {
		t.Error("withdrawing all releases left cached selections", releaseIDs(v.Saved))
	}
}

func TestNewestLookupSurvivesCacheWriteFailure(t *testing.T) {
	const a, b = "v0.1.0-beta.7", "v0.1.0-beta.8"
	f, store := newReleaseFixture(t, a, b)
	ctx := context.Background()
	f.publish(a)
	if err := store.refreshReleases(ctx); err != nil {
		t.Fatal(err)
	}
	if err := store.download(ctx, "1"); err != nil {
		t.Fatal(err)
	}
	// A directory at the metadata path blocks replacement even as an administrator.
	path := filepath.Join(store.root, newestFile)
	if err := os.Remove(path); err != nil {
		t.Fatal(err)
	}
	if err := os.Mkdir(path, 0700); err != nil {
		t.Fatal(err)
	}
	f.publish(b, a)
	if err := store.refreshReleases(ctx); err == nil || !strings.Contains(err.Error(), "could not save") {
		t.Fatal("expected a persistence warning", err)
	}
	if v := store.view(""); v.Newest != b || len(v.Saved) != 0 || !slices.Equal(releaseIDs(v.Releases), []string{"2"}) {
		t.Errorf("stale selection after failed write: %+v", v)
	}
	if _, err := store.build("1"); err == nil {
		t.Error("older dashboard still installs")
	}
	f.publish()
	if err := store.refreshReleases(ctx); err == nil {
		t.Fatal("expected a persistence warning for an empty list")
	}
	if _, err := store.build("1"); err == nil {
		t.Error("withdrawn dashboard still installs")
	}
	if err := os.Remove(path); err != nil {
		t.Fatal(err)
	}
	f.publish(a)
	if err := store.refreshReleases(ctx); err != nil {
		t.Fatal(err)
	}
	for _, s := range []*offlineStore{store, {root: store.root}} {
		if _, err := s.build("1"); err != nil {
			t.Error("lookup did not recover", err)
		}
	}
}

func TestLegacyCacheWithUnnumberedTagsSelectsOneAsset(t *testing.T) {
	const a, b = "2026nightly", "2026preview"
	f, store := newReleaseFixture(t, a, b)
	f.publish(b, a)
	ctx := context.Background()
	if err := store.refreshReleases(ctx); err != nil {
		t.Fatal(err)
	}
	for _, id := range []string{"1", "2"} {
		if err := store.download(ctx, id); err != nil {
			t.Fatal(err)
		}
	}
	if err := os.Remove(filepath.Join(store.root, newestFile)); err != nil {
		t.Fatal(err)
	}
	offline := &offlineStore{root: store.root}
	if v := offline.view(""); v.Newest != b || !slices.Equal(releaseIDs(v.Saved), []string{"2"}) {
		t.Errorf("ambiguous legacy cache: %+v", v)
	}
	if _, err := offline.build("1"); err == nil {
		t.Error("older asset still installs")
	}
}

func TestInterruptedLegacyDownloadDoesNotHideCompletedRelease(t *testing.T) {
	const a, b = "v0.1.0-beta.7", "v0.1.0-beta.8"
	f, store := newReleaseFixture(t, a, b)
	f.publish(a, b)
	ctx := context.Background()
	if err := store.refreshReleases(ctx); err != nil {
		t.Fatal(err)
	}
	for _, id := range []string{"1", "2"} {
		if err := store.download(ctx, id); err != nil {
			t.Fatal(err)
		}
	}
	if err := os.Remove(filepath.Join(store.root, newestFile)); err != nil {
		t.Fatal(err)
	}
	root := filepath.Join(store.root, "releases")
	for id, dir := range map[string]string{"1": backupPrefix + "1", "2": ".prepare-123"} {
		if err := os.Rename(filepath.Join(root, id), filepath.Join(root, dir)); err != nil {
			t.Fatal(err)
		}
	}
	offline := &offlineStore{root: store.root}
	if v := offline.view(""); v.Newest != a || v.PreferredID != "1" {
		t.Fatalf("interrupted download changed the offline selection: %+v", v)
	}
	if _, err := offline.build("1"); err != nil {
		t.Fatal(err)
	}
}

func TestBuildDuringReleaseLookup(t *testing.T) {
	// A release installer falls back to its bundled release while offline.
	// A custom bundle needs developer mode, see TestOnlyTheNewestReleaseInstalls.
	bundled := dashboardRelease
	t.Cleanup(func() { dashboardRelease = bundled })
	dashboardRelease = "v0.1.0-beta.8"
	started, resume := make(chan struct{}), make(chan struct{})
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		close(started)
		<-resume
		http.Error(w, "unavailable", http.StatusServiceUnavailable)
	}))
	defer server.Close()
	store := &offlineStore{root: t.TempDir(), api: server.URL, client: server.Client()}
	done := make(chan error, 1)
	go func() { done <- store.refreshReleases(context.Background()) }()
	<-started
	if _, err := store.build(""); err == nil {
		t.Error("accepted an install while waiting for the newest version")
	}
	close(resume)
	if err := <-done; err == nil {
		t.Fatal("expected failed lookup")
	}
	if _, err := store.build(""); err != nil {
		t.Fatal("offline fallback blocked", err)
	}
}

func TestBundledDashboardOlderThanTheNewestReleaseExplainsWhatToDo(t *testing.T) {
	bundled := dashboardRelease
	t.Cleanup(func() { dashboardRelease = bundled })
	store := &offlineStore{root: t.TempDir()}

	// A first start without internet knows of no newer release.
	dashboardRelease = "v0.1.0-beta.7"
	if v := store.view(""); v.BundledOutdated || v.Message != "" {
		t.Fatalf("%+v", v)
	}
	if _, err := store.build(""); err != nil {
		t.Fatal(err)
	}

	if err := store.rememberNewest(releaseOption{ID: "8", Tag: "v0.1.0-beta.8"}); err != nil {
		t.Fatal(err)
	}
	v := store.view("")
	if !v.BundledOutdated || v.Newest != "v0.1.0-beta.8" || !strings.Contains(v.Message, "v0.1.0-beta.8 is the newest release. Choose Get newest release") {
		t.Fatalf("%+v", v)
	}
	if _, err := store.build(""); err == nil || !strings.Contains(err.Error(), "Choose Get newest release") {
		t.Fatal(err)
	}
}

func TestDeveloperModeInstallsOlderReleases(t *testing.T) {
	bundled := dashboardRelease
	t.Cleanup(func() { dashboardRelease = bundled; developer.Store(false) })
	if developerMode() {
		t.Fatal("the installer must start with developer mode off")
	}
	dashboardRelease = "v0.1.0-beta.7"
	developer.Store(true)
	fixture, store := newReleaseFixture(t, "v0.1.0-beta.7", "v0.1.0-beta.8")
	fixture.publish("v0.1.0-beta.8", "v0.1.0-beta.7")
	ctx := context.Background()
	if err := store.refreshReleases(ctx); err != nil {
		t.Fatal(err)
	}
	if err := store.download(ctx, "1"); err != nil {
		t.Fatal(err)
	}
	v := store.view("")
	if !v.Developer || v.BundledOutdated || v.Newest != "v0.1.0-beta.8" || len(v.Releases) != 2 || !slices.Equal(releaseIDs(v.Saved), []string{"1"}) {
		t.Fatalf("developer mode hides older releases: %+v", v)
	}
	if b, err := store.build("1"); err != nil || b.release != "v0.1.0-beta.7" {
		t.Fatal("developer mode must install an older release", err)
	}
	if _, err := store.build(""); err != nil {
		t.Fatal("developer mode must install an older bundled dashboard", err)
	}
	// Turning developer mode off refuses older releases again.
	developer.Store(false)
	if _, err := store.build("1"); err == nil {
		t.Fatal("installed an older release after developer mode was turned off")
	}
	if v := store.view(""); v.Developer || len(v.Releases) != 1 {
		t.Fatalf("%+v", v)
	}
}

func TestAMissingConnectionIsReportedAsSuch(t *testing.T) {
	srv := httptest.NewServer(http.NotFoundHandler())
	store := &offlineStore{root: t.TempDir(), api: srv.URL, client: srv.Client()}
	// GitHub answered with an error: the PC is online.
	if _, err := store.newestRelease(context.Background()); err == nil || errors.Is(err, errNoConnection) {
		t.Fatal("an HTTP error is not a missing connection", err)
	}
	srv.Close()
	if _, err := store.newestRelease(context.Background()); !errors.Is(err, errNoConnection) {
		t.Fatal("no connection to GitHub must be reported as such", err)
	}
}

// developerModeOn turns developer mode on for one test.
func developerModeOn(t *testing.T) {
	t.Helper()
	developer.Store(true)
	t.Cleanup(func() { developer.Store(false) })
}

func TestLocalBuildsNeedDeveloperMode(t *testing.T) {
	store := &offlineStore{root: t.TempDir()}
	archive := zipFixture(t, "SupraLink/payload/SupraLink/", localFixture(t, "custom"))
	if _, err := store.importLocal("custom.zip", archive); err == nil || !strings.Contains(err.Error(), "developer mode") {
		t.Fatal("added a local build outside developer mode", err)
	}
	developerModeOn(t)
	local, err := store.importLocal("custom.zip", archive)
	if err != nil {
		t.Fatal(err)
	}
	if v := store.view(""); len(v.Saved) != 1 || v.PreferredID != local.ID {
		t.Fatalf("%+v", v)
	}
	if _, err := store.build(local.ID); err != nil {
		t.Fatal("a local build must install in developer mode", err)
	}
	// Turned off, developer mode hides local builds and refuses them.
	developer.Store(false)
	if v := store.view(""); len(v.Saved) != 0 || v.PreferredID != "" || v.Message != "" {
		t.Fatalf("%+v", v)
	}
	if _, err := store.build(local.ID); err == nil || !strings.Contains(err.Error(), "developer mode") {
		t.Fatal("installed a local build outside developer mode", err)
	}
}
