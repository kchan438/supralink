package main

import (
	"archive/zip"
	"bytes"
	"context"
	"debug/pe"
	"encoding/binary"
	"encoding/json"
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
	if name == "BoostDeck.manifest" {
		if prefix == "downloaded " {
			return "<plugin><config><parameters><WidgetDBFile>{pluginDir}/BoostDeck_ALL_Widgets.zip</WidgetDBFile></parameters></config></plugin>"
		}
		return "<plugin><config><parameters/></config></plugin>"
	}
	return prefix + name
}

func TestOfflineReleaseAndChart(t *testing.T) {
	names := append(append([]string(nil), dashboardFiles...), "BoostDeck_ALL_Widgets.zip")
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	for _, name := range names {
		w, err := z.Create("SupraLink/payload/BoostDeck/" + name)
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
			fmt.Fprintf(w, `[{"tag_name":"v2-beta","prerelease":true,"assets":[{"id":2,"name":%q,"digest":"sha256:%s"}]},{"tag_name":"v1","assets":[{"id":7,"name":%q,"digest":"sha256:%s"},{"id":1,"name":%q,"digest":"sha256:%s"}]}]`, releaseArchive, goodDigest, releaseArchive, goodDigest, dashboardArchive, goodDigest)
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
	if view.ChartDigest != chartDigest || len(view.Saved) != 1 || filepath.Base(view.Saved[0].ArchivePath) != dashboardArchive || view.PreferredID != "1" || !strings.HasPrefix(view.Chart, "Saved ") {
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
		data, err := fs.ReadFile(b.source, "payload/BoostDeck/"+name)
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
	delete(oldMeta.Files, "BoostDeck_ALL_Widgets.zip")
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
	if err := os.Remove(filepath.Join(cacheDir, "payload", "BoostDeck", "BoostDeck_ALL_Widgets.zip")); err != nil {
		t.Fatal(err)
	}
	if _, err := offline.build("1"); err != nil {
		t.Fatalf("could not upgrade five-file cache of a widget release: %v", err)
	}
	if info, err := os.Stat(filepath.Join(cacheDir, "release.json")); err != nil || !info.ModTime().Equal(savedAt) {
		t.Fatal("migration changed the release's original saved date", err)
	}
	upgraded, _, err := offline.saved("1")
	if err != nil || upgraded.Files["BoostDeck_ALL_Widgets.zip"] != digest([]byte(offlineFixtureContent("BoostDeck_ALL_Widgets.zip", "downloaded "))) {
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
	if err := os.WriteFile(filepath.Join(store.root, "releases", "1", "payload", "BoostDeck", dashboardFiles[0]), []byte("changed"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.Remove(filepath.Join(store.root, "releases", "1", "payload", "BoostDeck", "BoostDeck_ALL_Widgets.zip")); err != nil {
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
		got, err := os.ReadFile(filepath.Join(store.root, "releases", "1", "payload", "BoostDeck", name))
		if err != nil || string(got) != offlineFixtureContent(name, "downloaded ") {
			t.Fatalf("repair %s: %v", name, err)
		}
	}
	dir := filepath.Join(store.root, "releases", "1")
	if err := os.WriteFile(filepath.Join(dir, dashboardArchive), []byte("damaged ZIP"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := os.Remove(filepath.Join(dir, "payload", "BoostDeck", dashboardFiles[0])); err != nil {
		t.Fatal(err)
	}
	if view := offline.view(""); len(view.Saved) != 0 || view.PreferredID != "" || !strings.Contains(view.Message, "v1") {
		t.Fatalf("unusable release shown as ready: %+v", view)
	}
	if _, err := offline.build("1"); err == nil {
		t.Fatal("used damaged ZIP for repair")
	}
	// A concurrent cache repair or loss after verification cannot change a running install.
	data, err := fs.ReadFile(repaired.source, "payload/BoostDeck/"+dashboardFiles[0])
	if err != nil || string(data) != offlineFixtureContent(dashboardFiles[0], "downloaded ") {
		t.Fatal("verified build changed on disk", err)
	}
}

func TestDownloadRequiresDeclaredWidgetDB(t *testing.T) {
	for _, path := range []string{"{pluginDir}/BoostDeck_ALL_Widgets.zip", "{pluginDir}/unexpected.zip"} {
		t.Run(filepath.Base(path), func(t *testing.T) {
			var buf bytes.Buffer
			z := zip.NewWriter(&buf)
			for _, name := range dashboardFiles {
				w, err := z.Create("SupraLink/payload/BoostDeck/" + name)
				if err != nil {
					t.Fatal(err)
				}
				if name == "BoostDeck.manifest" {
					fmt.Fprintf(w, "<plugin><config><parameters><WidgetDBFile>%s</WidgetDBFile></parameters></config></plugin>", path)
				} else {
					fmt.Fprint(w, name)
				}
			}
			if err := z.Close(); err != nil {
				t.Fatal(err)
			}
			if _, err := readDashboardArchive(buf.Bytes()); err == nil {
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
	srv.Close()
	dir := filepath.Join(store.root, "releases", "3", "payload", "BoostDeck")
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
	if err := store.download(context.Background(), "3"); err == nil || !strings.Contains(err.Error(), "libBoostDeck.so") {
		t.Fatalf("missing embedded file: %v", err)
	}
	if view := store.view(""); len(view.Saved) != 0 {
		t.Fatalf("partial cache visible: %+v", view)
	}
}

func TestBundledBuildDoesNotWaitForSavedReleaseRepair(t *testing.T) {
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
		path := "payload/BoostDeck/" + name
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
