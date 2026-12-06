package main

import (
	"archive/zip"
	"bytes"
	"context"
	"encoding/json"
	"fmt"
	"io/fs"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// Leave the same on-disk state as an uncatchable stop of the publisher.
type interruptedPublisher struct {
	shellFixture
	after string
}

func (f interruptedPublisher) run(cmd string, data []byte, limit int) ([]byte, error) {
	if guardedTransactionCommand(cmd) && bytes.Contains(data, []byte("mode=publish\n")) {
		data = bytes.Replace(data, []byte(f.after), []byte(f.after+"\ntrap - 0; exit 1\n"), 1)
	}
	return f.shellFixture.run(cmd, data, limit)
}

func TestNextInstallRecoversInterruptedMigration(t *testing.T) {
	for point, after := range map[string]string{
		"backups":     "fi\ndone\nfor pref in tire-profile supralink.prefs; do",
		"publication": `"$ops" move "$tx/new-SupraLink" "$plugins/SupraLink"`,
		"commit":      `: > "$tx/committed"`,
	} {
		t.Run(point, func(t *testing.T) {
			dir := shellFixtureDir(t)
			fixture := shellFixture{dir: dir}
			run := func(r remoteRunner) (string, error) {
				return install(r, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink)
			}
			if _, err := run(fixture); err != nil {
				t.Fatal(err)
			}
			slot := filepath.Join(dir, "Plugins", "SupraLink")
			legacy := filepath.Join(dir, "Plugins", "BoostDeck")
			legacySource, err := fs.Sub(archivedInstallerSource(), "payload/BoostDeck")
			if err != nil {
				t.Fatal(err)
			}
			if err := os.CopyFS(legacy, legacySource); err != nil {
				t.Fatal(err)
			}
			if err := os.WriteFile(filepath.Join(legacy, "tire-profile"), []byte("legacy"), 0600); err != nil {
				t.Fatal(err)
			}
			if err := os.WriteFile(filepath.Join(slot, "tire-profile"), []byte("standalone"), 0600); err != nil {
				t.Fatal(err)
			}
			old := directorySnapshot(t, legacy)
			tx, err := run(interruptedPublisher{fixture, after})
			if err == nil {
				t.Fatal("missing simulated interruption")
			}
			if _, err := os.Stat(filepath.Join(dir, "GaugeDeck-install-lock")); err != nil {
				t.Fatal("expected journal", err)
			}
			retry, err := run(fixture)
			if err != nil {
				t.Fatal("retry", err)
			}
			backup := retry
			if point == "commit" {
				backup = tx
			}
			if got := directorySnapshot(t, filepath.Join(dir, filepath.Base(backup), "old-BoostDeck")); got != old {
				t.Fatal("lost original migration backup")
			}
			if _, err := os.Stat(legacy); !os.IsNotExist(err) {
				t.Fatal("duplicate legacy entry", err)
			}
			data, err := os.ReadFile(filepath.Join(slot, "tire-profile"))
			if err != nil || string(data) != "standalone" {
				t.Fatal("lost standalone setting", err)
			}
		})
	}
}

func TestIndependentUpdateThroughOfflineStore(t *testing.T) {
	dir := shellFixtureDir(t)
	var archive bytes.Buffer
	z := zip.NewWriter(&archive)
	for _, name := range dashboardFiles {
		path := "payload/SupraLink/" + name
		data, err := fs.ReadFile(bundled, path)
		if err != nil {
			t.Fatal(err)
		}
		if name == "SupraLink.manifest" {
			data = append(data, []byte("\n<!-- updated build -->\n")...)
		}
		entry, err := z.Create("SupraLink/" + path)
		if err != nil {
			t.Fatal(err)
		}
		if _, err = entry.Write(data); err != nil {
			t.Fatal(err)
		}
	}
	if err := z.Close(); err != nil {
		t.Fatal(err)
	}
	release := releaseOption{ID: "22", Tag: "independent-update", Digest: digest(archive.Bytes()), Archive: dashboardArchive}
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Header.Get("Authorization") != "" {
			t.Error("authenticated download")
		}
		w.Write(archive.Bytes())
	}))
	defer server.Close()
	store := offlineStore{root: t.TempDir(), api: server.URL, client: server.Client(), releases: []releaseOption{release}}
	if err := store.download(context.Background(), release.ID); err != nil {
		t.Fatal(err)
	}
	server.Close()
	for _, id := range []string{"", release.ID, release.ID} {
		build, err := store.build(id)
		if err != nil {
			t.Fatal(err)
		}
		if _, err = install(shellFixture{dir: dir}, build.source, "169.254.76.53", panel{1280, 480}, false, supraLink); err != nil {
			t.Fatal(err)
		}
	}
}

func TestIndependentInstallPreservesOccupiedDestinationAndConnector(t *testing.T) {
	for _, name := range []string{"SupraLink", "OtherApp"} {
		t.Run(name, func(t *testing.T) {
			dir := shellFixtureDir(t)
			slot := filepath.Join(dir, "Plugins", name)
			if err := os.MkdirAll(slot, 0755); err != nil {
				t.Fatal(err)
			}
			manifest := fmt.Sprintf("<plugin><name>%s</name><config><dependencies><pluginAppConnector><id>243</id></pluginAppConnector></dependencies></config></plugin>", name)
			if err := os.WriteFile(filepath.Join(slot, name+".manifest"), []byte(manifest), 0644); err != nil {
				t.Fatal(err)
			}
			before := directorySnapshot(t, slot)
			if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); err == nil {
				t.Fatal("replaced an unrecognized registration")
			}
			if directorySnapshot(t, slot) != before {
				t.Fatal("changed an unrecognized registration")
			}
		})
	}
}

func TestRecoveryPreservesActiveInstall(t *testing.T) {
	dir := shellFixtureDir(t)
	const id = "GaugeDeck-1000000000000000"
	if err := os.MkdirAll(filepath.Join(dir, id, fmt.Sprintf("owner-%d", os.Getpid())), 0700); err != nil {
		t.Fatal(err)
	}
	lock := filepath.Join(dir, "GaugeDeck-install-lock")
	content := []byte("SupraLink-v1 " + id + "\n")
	if err := os.WriteFile(lock, content, 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); err == nil || !strings.Contains(err.Error(), "still active") {
		t.Fatal("did not detect the active publisher", err)
	}
	got, err := os.ReadFile(lock)
	if err != nil || !bytes.Equal(got, content) {
		t.Fatal("changed the active journal", err)
	}
}

func TestOldSlotArchiveAndOfflineCacheExplainUpgrade(t *testing.T) {
	var archive bytes.Buffer
	z := zip.NewWriter(&archive)
	entry, err := z.Create("SupraLink/payload/BoostDeck/BoostDeck.manifest")
	if err != nil {
		t.Fatal(err)
	}
	fmt.Fprint(entry, "legacy")
	if err = z.Close(); err != nil {
		t.Fatal(err)
	}
	if _, err = readDashboardArchive(archive.Bytes(), dashboardFiles); err != errLegacyDashboard {
		t.Fatalf("old archive: %v", err)
	}
	store := offlineStore{root: t.TempDir()}
	meta := preparedRelease{Release: releaseOption{ID: "1", Tag: "old-release", Digest: digest(archive.Bytes())}, Files: map[string]string{"BoostDeck.manifest": digest([]byte("legacy"))}}
	dir := filepath.Join(store.root, "releases", "1")
	if err = os.MkdirAll(dir, 0700); err != nil {
		t.Fatal(err)
	}
	data, err := json.Marshal(meta)
	if err != nil {
		t.Fatal(err)
	}
	if err = os.WriteFile(filepath.Join(dir, "release.json"), data, 0600); err != nil {
		t.Fatal(err)
	}
	view := store.view("")
	if len(view.Saved) != 0 || !strings.Contains(view.Message, "old-release") || !strings.Contains(view.Message, "Bundled dashboard") {
		t.Fatal(view)
	}
	if _, err = store.build("1"); err != errLegacyDashboard {
		t.Fatal(err)
	}
}
