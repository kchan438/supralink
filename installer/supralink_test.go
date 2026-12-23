package main

import (
	"bytes"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestSupraLinkDashboardOnly(t *testing.T) {
	entries, err := bundled.ReadDir("payload")
	if err != nil || len(entries) != 2 || entries[0].Name() != "SupraLink" || entries[1].Name() != "tools" {
		t.Fatalf("unexpected dashboard package contents: %v, %v", entries, err)
	}
	for _, in := range []request{{Apps: []string{"ID6FullBoostDeck"}}, {Apps: []string{"HudTest"}}, {Apps: []string{"BoostDeck"}},
		{Apps: []string{"SupraLink"}, EntryNav: true}, {Apps: []string{"SupraLink"}, Fullscreen: true}} {
		if !strings.Contains(perform(in, bundledBuild()).Message, "only the SupraLink dashboard") {
			t.Fatalf("did not reject unrelated installer request: %+v", in)
		}
	}
	if apps[0].name != "SupraLink" || apps[0].worker != "supralink-collector-qnx" || apps[0].connector != "130" {
		t.Fatalf("unexpected SupraLink slot: %+v", apps[0])
	}
}

// writePlugin creates a plugin folder with a manifest and the given files.
func writePlugin(t *testing.T, dir, name, connector string, files map[string][]byte) string {
	t.Helper()
	slot := filepath.Join(dir, "Plugins", name)
	if err := os.MkdirAll(slot, 0755); err != nil {
		t.Fatal(err)
	}
	manifest := fmt.Sprintf("<plugin><name>%s</name><config><dependencies><pluginAppConnector><id>%s</id></pluginAppConnector></dependencies></config></plugin>", name, connector)
	if err := os.WriteFile(filepath.Join(slot, name+".manifest"), []byte(manifest), 0644); err != nil {
		t.Fatal(err)
	}
	for file, contents := range files {
		if err := os.WriteFile(filepath.Join(slot, file), contents, 0600); err != nil {
			t.Fatal(err)
		}
	}
	return slot
}

// supraLinkSettingsFixture holds one file for each setting SupraLink keeps.
func supraLinkSettingsFixture(prefs []byte) map[string][]byte {
	return map[string][]byte{
		"tire-profile": prefs, "supralink.prefs": {0x06, 1, 0, 0}, "warning-limits": bytes.Repeat([]byte{1}, 32),
		"bar-colors": {2, 0, 0, 0}, "value-display": {4, 0, 0, 0}, "peak-markers": {1, 0, 0, 0}, "shift-points": {'S', 'P', 'S', '1', 0xd8, 0x0e, 0, 0, 0x0c, 0x17, 0, 0, 0x38, 0x18, 0, 0},
		"head-unit-stats": {1, 0, 0, 0}, "free-notice": {3, 0, 0, 0},
		"tuning-suite": {3, 0, 0, 0}, "mg-flasher-profile": []byte("MGF73 GEN2\n"), "tuning-preferences": {5, 0, 0, 0},
	}
}

func checkFiles(t *testing.T, base string, want map[string][]byte) {
	t.Helper()
	for file, contents := range want {
		got, err := os.ReadFile(filepath.Join(base, file))
		if err != nil || !bytes.Equal(got, contents) {
			t.Fatalf("%s in %s: got %x, want %x, error %v", file, base, got, contents, err)
		}
	}
}

func TestSupraLinkTuningSettingsAcrossReinstalls(t *testing.T) {
	dir := shellFixtureDir(t)
	slot := filepath.Join(dir, "Plugins", "SupraLink")
	reinstall := func() {
		t.Helper()
		if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, apps[0]); err != nil {
			t.Fatal(err)
		}
	}
	reinstall()
	for _, name := range []string{"tuning-suite", "mg-flasher-profile", "tuning-preferences"} {
		if _, err := os.Lstat(filepath.Join(slot, name)); !os.IsNotExist(err) {
			t.Fatalf("fresh installation unexpectedly created %s: %v", name, err)
		}
	}
	// The original installer wrote only tuning-suite and the MG profile.
	// Reinstall again after the new dashboard saves each platform's lock.
	for suite := byte(0); suite <= 3; suite++ {
		settings := map[string][]byte{"tuning-suite": {suite, 0, 0, 0}, "mg-flasher-profile": []byte("MGF73 GEN1\n")}
		if suite != 0 {
			settings["tuning-preferences"] = []byte{1 << (suite - 1), 0, 0, 0}
		}
		for name, data := range settings {
			if err := os.WriteFile(filepath.Join(slot, name), data, 0600); err != nil {
				t.Fatal(err)
			}
		}
		reinstall()
		checkFiles(t, slot, settings)
	}
}

func TestSupraLinkUpgradeRetainsDashboardAndTireSettings(t *testing.T) {
	manual := [48]byte{'S', 'L', 'T', '1', 4: 95, 8: 140, 12: 1, 16: 0x40, 17: 1, 20: 0x54, 21: 1}
	for name, prefs := range map[string][]byte{
		"legacy": []byte("bridgestone-potenza-re-71rz"),
		"manual": manual[:],
	} {
		t.Run(name, func(t *testing.T) {
			dir := shellFixtureDir(t)
			settings := supraLinkSettingsFixture(prefs)
			slot := writePlugin(t, dir, "SupraLink", "130", settings)
			stale := []string{"supralink.prefs.tmp", "tire-profile.aBc123", "warning-limits.aBc123", "bar-colors.tmp", "value-display.tmp", "peak-markers.tmp", "shift-points.aBc123", "head-unit-stats.tmp", "free-notice.tmp",
				"tuning-suite.tmp", "mg-flasher-profile.tmp", "tuning-preferences.tmp"}
			for _, file := range stale {
				if err := os.WriteFile(filepath.Join(slot, file), []byte("interrupted write"), 0600); err != nil {
					t.Fatal(err)
				}
			}
			lastPercent := 0
			progress := func(percent int, phase string) {
				if percent < lastPercent || percent >= 100 || phase == "" {
					t.Fatalf("invalid install progress: %d after %d (%q)", percent, lastPercent, phase)
				}
				lastPercent = percent
			}
			tx, err := installWithProgress(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, progress, apps[0])
			if err == nil && lastPercent != 99 {
				t.Fatalf("missing final readback milestone: %d", lastPercent)
			}
			if err != nil {
				t.Fatal(err)
			}
			checkFiles(t, slot, settings)
			checkFiles(t, filepath.Join(dir, filepath.Base(tx), "old-SupraLink"), settings)
			for _, file := range stale {
				if _, err := os.Lstat(filepath.Join(slot, file)); !os.IsNotExist(err) {
					t.Fatalf("temporary file %s in the new slot: %v", file, err)
				}
			}
		})
	}
}

func TestSupraLinkMovesOutOfTheBoostDeckFolder(t *testing.T) {
	dir := shellFixtureDir(t)
	settings := supraLinkSettingsFixture([]byte("bridgestone-potenza-re-71rz"))
	files := map[string][]byte{"BoostDeck.xml": []byte(`<?xml version='1.0' encoding='utf-8'?><pluginApps><pluginApp text="SupraLink"/></pluginApps>`)}
	for name, contents := range settings {
		files[name] = contents
	}
	writePlugin(t, dir, "BoostDeck", "100", files)
	tx, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, apps[0])
	if err != nil {
		t.Fatal(err)
	}
	if _, err := os.Lstat(filepath.Join(dir, "Plugins", "BoostDeck")); !os.IsNotExist(err) {
		t.Fatalf("SupraLink is still in the BoostDeck folder: %v", err)
	}
	checkFiles(t, filepath.Join(dir, filepath.Base(tx), "old-BoostDeck"), files)
	checkFiles(t, filepath.Join(dir, "Plugins", "SupraLink"), settings)
}

func TestSupraLinkInstallsNextToBoostDeck(t *testing.T) {
	dir := shellFixtureDir(t)
	stock := map[string][]byte{
		"BoostDeck.xml":   []byte(`<?xml version='1.0' encoding='utf-8'?><pluginApps><pluginApp text="BoostDeck"/></pluginApps>`),
		"supralink.prefs": {1, 0, 0, 0},
	}
	boost := writePlugin(t, dir, "BoostDeck", "100", stock)
	tx, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, apps[0])
	if err != nil {
		t.Fatal(err)
	}
	checkFiles(t, boost, stock)
	if _, err := os.Lstat(filepath.Join(dir, filepath.Base(tx), "old-BoostDeck")); !os.IsNotExist(err) {
		t.Fatalf("BoostDeck was moved: %v", err)
	}
	// BoostDeck's own files are not SupraLink's settings.
	if _, err := os.Lstat(filepath.Join(dir, "Plugins", "SupraLink", "supralink.prefs")); !os.IsNotExist(err) {
		t.Fatalf("copied a file from BoostDeck: %v", err)
	}
	if got, err := os.ReadDir(filepath.Join(dir, "Plugins")); err != nil || len(got) != 2 {
		t.Fatalf("expected BoostDeck and SupraLink: %v, %v", got, err)
	}
}

func TestSupraLinkUpgradeRollsBackUnsafeTireSettings(t *testing.T) {
	for _, folder := range []string{"SupraLink", "BoostDeck"} {
		t.Run(folder, func(t *testing.T) {
			dir := shellFixtureDir(t)
			connector := map[string]string{"SupraLink": "130", "BoostDeck": "100"}[folder]
			files := map[string][]byte{}
			if folder == "BoostDeck" {
				files["BoostDeck.xml"] = []byte(`<pluginApps><pluginApp text="SupraLink"/></pluginApps>`)
			}
			slot := writePlugin(t, dir, folder, connector, files)
			manifest := filepath.Join(slot, folder+".manifest")
			original, err := os.ReadFile(manifest)
			if err != nil {
				t.Fatal(err)
			}
			settings := filepath.Join(slot, "tire-profile")
			if err := os.Symlink(manifest, settings); err != nil {
				t.Fatal(err)
			}
			if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, apps[0]); err == nil {
				t.Fatal("upgrade followed or discarded a tire settings symlink")
			}
			if got, err := os.ReadFile(manifest); err != nil || !bytes.Equal(got, original) {
				t.Fatalf("previous plugin not restored: %q, %v", got, err)
			}
			if got, err := os.Readlink(settings); err != nil || got != manifest {
				t.Fatalf("original link not restored: %q, %v", got, err)
			}
			if folder == "BoostDeck" {
				if _, err := os.Lstat(filepath.Join(dir, "Plugins", "SupraLink")); !os.IsNotExist(err) {
					t.Fatalf("SupraLink was published after the rollback: %v", err)
				}
			}
		})
	}
}

func TestSupraLinkLeavesAnNBTAppsInstallAlone(t *testing.T) {
	dir := shellFixtureDir(t)
	saved := nbtappsPackage
	nbtappsPackage = filepath.Join(t.TempDir(), "com.github.kchan438.supralink")
	defer func() { nbtappsPackage = saved }()
	if err := os.Mkdir(nbtappsPackage, 0755); err != nil {
		t.Fatal(err)
	}
	slot := writePlugin(t, dir, "SupraLink", "130", map[string][]byte{"supralink.prefs": {1, 0, 0, 0}})
	if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, apps[0]); err == nil || !strings.Contains(err.Error(), "NBTApps") {
		t.Fatalf("installed over an NBTApps package: %v", err)
	}
	checkFiles(t, slot, map[string][]byte{"supralink.prefs": {1, 0, 0, 0}})
	if leftovers, err := filepath.Glob(filepath.Join(dir, "GaugeDeck-*")); err != nil || len(leftovers) != 0 {
		t.Fatalf("refused install left a transaction: %v, %v", leftovers, err)
	}
}

func TestSupraLinkConnectorMustBeFree(t *testing.T) {
	dir := shellFixtureDir(t)
	writePlugin(t, dir, "OtherApp", "130", nil)
	if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, apps[0]); err == nil || !strings.Contains(err.Error(), "connector 130") {
		t.Fatalf("installed with a connector in use: %v", err)
	}
	if _, err := os.Lstat(filepath.Join(dir, "Plugins", "SupraLink")); !os.IsNotExist(err) {
		t.Fatalf("SupraLink was published: %v", err)
	}
}

func TestSupraLinkPackage(t *testing.T) {
	dir := shellFixtureDir(t)
	slot := writePlugin(t, dir, "SupraLink", "130", nil)
	original, err := os.ReadFile(filepath.Join(slot, "SupraLink.manifest"))
	if err != nil {
		t.Fatal(err)
	}
	tx, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, apps[0])
	if err != nil {
		t.Fatal(err)
	}
	check := func(path string, want []byte) {
		t.Helper()
		got, err := os.ReadFile(path)
		if err != nil || !bytes.Equal(got, want) {
			t.Fatalf("unexpected contents for %s: %v", path, err)
		}
	}
	check(filepath.Join(dir, filepath.Base(tx), "old-SupraLink", "SupraLink.manifest"), original)
	check(filepath.Join(slot, "gateway-ip.txt"), []byte("169.254.76.53\n"))
	files, err := bundled.ReadDir("payload/SupraLink")
	if err != nil || len(files) != 6 {
		t.Fatalf("invalid embedded payload: %v", err)
	}
	for _, f := range files {
		want, err := bundled.ReadFile("payload/SupraLink/" + f.Name())
		if err != nil {
			t.Fatal(err)
		}
		check(filepath.Join(slot, f.Name()), want)
	}
	if got, err := os.ReadDir(filepath.Dir(slot)); err != nil || len(got) != 1 {
		t.Fatal("unexpected change to another menu", err)
	}
	for _, other := range []request{{Apps: []string{"ShiftDeck"}}, {CarPlay: true}, {Apps: []string{"SupraLink"}, Uninstall: true}, {Apps: []string{"ShiftDeck", "SupraLink"}, Uninstall: true}, {Apps: []string{"ShiftDeck"}, Uninstall: true, CheckOnly: true}} {
		if _, err := installMenus(other); err == nil {
			t.Fatalf("unexpectedly accepted out-of-scope operation: %+v", other)
		}
	}
}

func TestSupraLinkRemoveShiftDeck(t *testing.T) {
	dir := shellFixtureDir(t)
	fixture := shellFixture{dir: dir}
	for _, name := range []string{"BoostDeck", "ShiftDeck"} {
		slot := filepath.Join(dir, "Plugins", name)
		if err := os.MkdirAll(slot, 0755); err != nil {
			t.Fatal(err)
		}
		app, err := choose([]string{name})
		if err != nil {
			t.Fatal(err)
		}
		manifest := fmt.Sprintf("<plugin><name>%s</name><config><dependencies><pluginAppConnector><id>%s</id></pluginAppConnector></dependencies></config></plugin>", name, app[0].connector)
		if err := os.WriteFile(filepath.Join(slot, name+".manifest"), []byte(manifest), 0644); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(filepath.Join(slot, "settings"), []byte(name), 0600); err != nil {
			t.Fatal(err)
		}
	}
	shift, err := choose([]string{"ShiftDeck"})
	if err != nil {
		t.Fatal(err)
	}
	got := removeShiftDeck(fixture, shift)
	_, backup, ok := strings.Cut(got.Message, "Backup: ")
	if got.State != "uninstalled" || !ok {
		t.Fatalf("missing backup: %+v", got)
	}
	if _, err := os.Stat(filepath.Join(dir, "Plugins", "ShiftDeck")); !os.IsNotExist(err) {
		t.Fatal("ShiftDeck still present", err)
	}
	for path, want := range map[string]string{"Plugins/BoostDeck/settings": "BoostDeck", filepath.Base(backup) + "/old-ShiftDeck/settings": "ShiftDeck"} {
		data, err := os.ReadFile(filepath.Join(dir, path))
		if err != nil || string(data) != want {
			t.Fatal(path, err)
		}
	}
	if again := removeShiftDeck(fixture, shift); again.Message != "ShiftDeck is already absent." {
		t.Fatal(again)
	}
}
