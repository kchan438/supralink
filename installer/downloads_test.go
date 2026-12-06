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

const validDownloadManifest = `<plugin><name>SupraLink</name><type>App</type><file>{pluginDir}/SupraLink</file>
<config><autoStart>yes</autoStart><dependencies><pluginAppConnector><type>Etch</type><id>243</id><asyncCallbacks>yes</asyncCallbacks></pluginAppConnector></dependencies>
<parameters><DescFile>{pluginDir}/SupraLink.xml</DescFile><ImageDBFile>{pluginDir}/SupraLink_ALL_Images.zip</ImageDBFile></parameters></config></plugin>`

func downloadFixtureFile(name, manifest, prefix string) string {
	if name == "SupraLink.manifest" {
		return manifest
	}
	return prefix + name
}

func dashboardFixtureArchive(t *testing.T, manifest string) []byte {
	t.Helper()
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	for _, name := range dashboardFiles {
		w, err := z.Create("SupraLink/payload/SupraLink/" + name)
		if err != nil {
			t.Fatal(err)
		}
		if _, err := fmt.Fprint(w, downloadFixtureFile(name, manifest, "downloaded ")); err != nil {
			t.Fatal(err)
		}
	}
	if err := z.Close(); err != nil {
		t.Fatal(err)
	}
	return buf.Bytes()
}

func TestOfflineReleaseAndChart(t *testing.T) {
	originalArchive := dashboardFixtureArchive(t, validDownloadManifest)
	chart := bytes.ReplaceAll(compatibilityData, []byte("NBTevo_K17052I"), []byte("NBTevo_Z24000I"))
	archive := originalArchive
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
	for _, name := range dashboardFiles {
		data, err := fs.ReadFile(b.source, "payload/SupraLink/"+name)
		if err != nil || string(data) != downloadFixtureFile(name, validDownloadManifest, "downloaded ") {
			t.Fatal(name, err)
		}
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
	if err := os.WriteFile(archivePath, originalArchive, 0600); err != nil {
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
	if err := os.Remove(filepath.Join(store.root, "releases", "1", "payload", "SupraLink", dashboardFiles[1])); err != nil {
		t.Fatal(err)
	}
	if view := offline.view(""); len(view.Saved) != 1 || view.PreferredID != "1" {
		t.Fatalf("failed to repair offline: %+v", view)
	}
	repaired, err := offline.build("1")
	if err != nil {
		t.Fatal(err)
	}
	for _, name := range dashboardFiles {
		got, err := os.ReadFile(filepath.Join(store.root, "releases", "1", "payload", "SupraLink", name))
		if err != nil || string(got) != downloadFixtureFile(name, validDownloadManifest, "downloaded ") {
			t.Fatalf("repair %s: %v", name, err)
		}
	}
	dir := filepath.Join(store.root, "releases", "1")
	if err := os.WriteFile(filepath.Join(dir, dashboardArchive), []byte("damaged ZIP"), 0600); err != nil {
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
	data, err := fs.ReadFile(repaired.source, "payload/SupraLink/"+dashboardFiles[0])
	if err != nil || string(data) != downloadFixtureFile(dashboardFiles[0], validDownloadManifest, "downloaded ") {
		t.Fatal("verified build changed on disk", err)
	}
}

func TestDownloadRejectsIncompatibleManifest(t *testing.T) {
	archive := dashboardFixtureArchive(t, strings.Replace(validDownloadManifest, "<id>243</id>", "<id>242</id>", 1))
	release := releaseOption{ID: "8", Tag: "wrong-connector", Digest: digest(archive), Archive: dashboardArchive}
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) { w.Write(archive) }))
	defer server.Close()
	store := offlineStore{root: t.TempDir(), api: server.URL, client: server.Client(), releases: []releaseOption{release}}
	if err := store.download(context.Background(), release.ID); err != errIncompatibleManifest {
		t.Errorf("expected a manifest error for the wrong connector, got %v", err)
	}
	if _, err := os.Stat(filepath.Join(store.root, "releases", release.ID)); !os.IsNotExist(err) {
		t.Fatalf("incompatible download published: %v", err)
	}
}

func TestIndependentManifestRequiresUnambiguousRegistration(t *testing.T) {
	if !independentManifest([]byte("\uFEFF" + validDownloadManifest)) {
		t.Fatal("valid UTF-8 manifest with a byte order mark rejected")
	}
	if !independentManifest([]byte(validDownloadManifest + "\n<!-- release metadata -->\n")) {
		t.Fatal("valid independent manifest rejected")
	}
	for _, change := range []struct{ before, after string }{
		{"<type>App</type>", ""},
		{"<type>App</type>", "<type>Library</type>"},
		{"<type>Etch</type>", ""},
		{"<type>Etch</type>", "<type>Other</type>"},
		{"<id>243</id>", "<id>242</id><id>243</id>"},
		{"<name>SupraLink</name>", "<name>SupraLink</name><name>Other</name>"},
		{"<dependencies>", "<dependencies/><dependencies>"},
		{"<pluginAppConnector>", "<pluginAppConnector/><pluginAppConnector>"},
		{"<type>App</type>", "<type>App<extra/></type>"},
		{"<autoStart>yes</autoStart>", "<autoStart>no</autoStart>"},
		{"<asyncCallbacks>yes</asyncCallbacks>", ""},
		{"</plugin>", "</plugin><plugin/>"},
	} {
		t.Run(change.before+"->"+change.after, func(t *testing.T) {
			modified := strings.Replace(validDownloadManifest, change.before, change.after, 1)
			if independentManifest([]byte(modified)) {
				t.Fatal("accepted conflicting or incomplete registration")
			}
		})
	}
}

func TestSavedReleaseRejectsIncompatibleManifest(t *testing.T) {
	const malformed = "<plugin>"
	archive := dashboardFixtureArchive(t, malformed)
	release := releaseOption{ID: "8", Tag: "bad-manifest", Digest: digest(archive), Archive: dashboardArchive}
	for state, missing := range map[string]string{"intact": "", "recover-manifest": "SupraLink.manifest", "recover-other-file": "SupraLink.xml"} {
		t.Run(state, func(t *testing.T) {
			store := offlineStore{root: t.TempDir()}
			dir := filepath.Join(store.root, "releases", release.ID)
			payload := filepath.Join(dir, "payload", "SupraLink")
			if err := os.MkdirAll(payload, 0700); err != nil {
				t.Fatal(err)
			}
			meta := preparedRelease{Release: release, Files: make(map[string]string)}
			for _, name := range dashboardFiles {
				data := []byte(downloadFixtureFile(name, malformed, "downloaded "))
				meta.Files[name] = digest(data)
				if name != missing {
					if err := os.WriteFile(filepath.Join(payload, name), data, 0600); err != nil {
						t.Fatal(err)
					}
				}
			}
			encoded, err := json.Marshal(meta)
			if err != nil {
				t.Fatal(err)
			}
			if err := os.WriteFile(filepath.Join(dir, "release.json"), encoded, 0600); err != nil {
				t.Fatal(err)
			}
			if err := os.WriteFile(filepath.Join(dir, dashboardArchive), archive, 0600); err != nil {
				t.Fatal(err)
			}
			if _, err := store.build(release.ID); err != errIncompatibleManifest {
				t.Errorf("expected a manifest error for the saved dashboard, got %v", err)
			}
			if view := store.view(""); len(view.Saved) != 0 || view.PreferredID != "" || !strings.Contains(view.Message, release.Tag) {
				t.Errorf("incompatible saved dashboard in library: %+v", view)
			}
			if missing != "" {
				if _, err := os.Stat(filepath.Join(payload, missing)); !os.IsNotExist(err) {
					t.Fatalf("published repaired file from incompatible release: %v", err)
				}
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
		if err != nil || string(got) != downloadFixtureFile(name, validDownloadManifest, "released ") {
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
	if err := store.download(context.Background(), "3"); err == nil || !strings.Contains(err.Error(), "libSupraLink.so") {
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
		path := "payload/SupraLink/" + name
		data := downloadFixtureFile(name, validDownloadManifest, "released ")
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
