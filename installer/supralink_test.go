package main

import (
	"bytes"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

type readbackFailure struct{ shellFixture }

func (f readbackFailure) run(cmd string, data []byte, limit int) ([]byte, error) {
	if guardedTransactionCommand(cmd) && bytes.Contains(data, []byte("mode=publish\n")) {
		data = bytes.Replace(data, []byte("same_files \"$tx/ref-new\""), []byte("echo damaged > \"$plugins/SupraLink/libSupraLink.so\"\nsame_files \"$tx/ref-new\""), 1)
	}
	return f.shellFixture.run(cmd, data, limit)
}

func TestIndependentInstallAndMigration(t *testing.T) {
	for _, state := range []string{"empty", "boostdeck", "verified", "mixed", "extra"} {
		t.Run(state, func(t *testing.T) {
			dir := shellFixtureDir(t)
			plugins := filepath.Join(dir, "Plugins")
			old := filepath.Join(plugins, "BoostDeck")
			app := filepath.Join(plugins, "SupraLink")
			if state != "empty" {
				if err := os.MkdirAll(old, 0755); err != nil {
					t.Fatal(err)
				}
				source := archivedInstallerSource()
				files, err := fs.Glob(source, "payload/BoostDeck/*")
				if err != nil || len(files) != 5 {
					t.Fatalf("legacy fixture: %v, %v", files, err)
				}
				for _, file := range files {
					name := filepath.Base(file)
					data, err := fs.ReadFile(source, file)
					if err != nil {
						t.Fatal(err)
					}
					if state == "boostdeck" || (state == "mixed" && name == "boostdeck-collector-qnx") {
						if name != "BoostDeck.manifest" {
							data = []byte("stock " + name)
						}
					}
					if err = os.WriteFile(filepath.Join(old, name), data, 0755); err != nil {
						t.Fatal(err)
					}
				}
				if err = os.WriteFile(filepath.Join(old, "tire-profile"), []byte("legacy setting"), 0600); err != nil {
					t.Fatal(err)
				}
				if state == "extra" {
					if err = os.WriteFile(filepath.Join(old, "foreign"), []byte("keep"), 0600); err != nil {
						t.Fatal(err)
					}
				}
			}
			before := directorySnapshot(t, old)
			fixture := shellFixture{dir: dir}
			if _, err := install(readbackFailure{fixture}, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); err == nil {
				t.Fatal("failed readback reported success")
			}
			if got := directorySnapshot(t, old); got != before {
				t.Fatal("rollback changed the original slot")
			}
			if _, err := os.Stat(app); !os.IsNotExist(err) {
				t.Fatalf("unexpected published app after rollback: %v", err)
			}
			tx, err := install(fixture, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink)
			if err != nil {
				t.Fatal(err)
			}
			if state == "verified" {
				if got := directorySnapshot(t, old); got != "" {
					t.Fatal("verified legacy entry still present")
				}
				if got := directorySnapshot(t, filepath.Join(dir, filepath.Base(tx), "old-BoostDeck")); got != before {
					t.Fatal("incomplete migration backup")
				}
				if data, err := os.ReadFile(filepath.Join(app, "tire-profile")); err != nil || string(data) != "legacy setting" {
					t.Fatal("missing migrated preference", err)
				}
			} else if got := directorySnapshot(t, old); got != before {
				t.Fatal("install changed BoostDeck")
			}
			if err := os.WriteFile(filepath.Join(app, "supralink.prefs"), []byte("standalone"), 0600); err != nil {
				t.Fatal(err)
			}
			if _, err := install(fixture, bundled, "169.254.76.54", panel{1280, 480}, false, supraLink); err != nil {
				t.Fatal(err)
			}
			if data, err := os.ReadFile(filepath.Join(app, "supralink.prefs")); err != nil || string(data) != "standalone" {
				t.Fatal("lost standalone preferences", err)
			}
			if state != "verified" && directorySnapshot(t, old) != before {
				t.Fatal("update changed BoostDeck")
			}
		})
	}
}

func directorySnapshot(t *testing.T, dir string) string {
	t.Helper()
	files, err := os.ReadDir(dir)
	if os.IsNotExist(err) {
		return ""
	}
	if err != nil {
		t.Fatal(err)
	}
	var snapshot strings.Builder
	for _, f := range files {
		info, err := f.Info()
		if err != nil {
			t.Fatal(err)
		}
		data, err := os.ReadFile(filepath.Join(dir, f.Name()))
		if err != nil {
			t.Fatal(err)
		}
		fmt.Fprintf(&snapshot, "%s %s %s\n", f.Name(), info.Mode(), digest(data))
	}
	return snapshot.String()
}

func TestSupraLinkDashboardOnly(t *testing.T) {
	entries, err := bundled.ReadDir("payload")
	if err != nil || len(entries) != 2 || entries[0].Name() != "SupraLink" || entries[1].Name() != "tools" {
		t.Fatalf("unexpected dashboard package contents: %v, %v", entries, err)
	}
	for _, in := range []request{{Apps: []string{"BoostDeck"}}, {Apps: []string{"ID6FullBoostDeck"}}, {Apps: []string{"HudTest"}},
		{Apps: []string{"BoostDeck"}, EntryNav: true}, {Apps: []string{"BoostDeck"}, Fullscreen: true}} {
		if !strings.Contains(perform(in, bundledBuild()).Message, "only the SupraLink dashboard") {
			t.Fatalf("did not reject unrelated installer request: %+v", in)
		}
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
			slot := filepath.Join(dir, "Plugins", "SupraLink")
			if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); err != nil {
				t.Fatal(err)
			}
			settings := map[string][]byte{"tire-profile": prefs, "supralink.prefs": {0x06, 1, 0, 0}}
			for file, contents := range settings {
				if err := os.WriteFile(filepath.Join(slot, file), contents, 0600); err != nil {
					t.Fatal(err)
				}
			}
			stale := []string{"supralink.prefs.tmp", "tire-profile.aBc123"}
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
			tx, err := installWithProgress(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, progress, supraLink)
			if err == nil && lastPercent != 99 {
				t.Fatalf("missing final readback milestone: %d", lastPercent)
			}
			if err != nil {
				t.Fatal(err)
			}
			for _, base := range []string{slot, filepath.Join(dir, filepath.Base(tx), "old-SupraLink")} {
				for file, want := range settings {
					got, err := os.ReadFile(filepath.Join(base, file))
					if err != nil || !bytes.Equal(got, want) {
						t.Fatalf("%s in %s: got %x, want %x, error %v", file, base, got, want, err)
					}
				}
			}
			for _, file := range stale {
				if _, err := os.Lstat(filepath.Join(slot, file)); !os.IsNotExist(err) {
					t.Fatalf("temporary file %s in the new slot: %v", file, err)
				}
			}
		})
	}
}

func TestSupraLinkUpgradeRollsBackUnsafeTireSettings(t *testing.T) {
	dir := shellFixtureDir(t)
	slot := filepath.Join(dir, "Plugins", "SupraLink")
	if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); err != nil {
		t.Fatal(err)
	}
	manifest := filepath.Join(slot, "SupraLink.manifest")
	original, err := os.ReadFile(manifest)
	if err != nil {
		t.Fatal(err)
	}
	settings := filepath.Join(slot, "tire-profile")
	if err := os.Symlink(manifest, settings); err != nil {
		t.Fatal(err)
	}
	if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); err == nil {
		t.Fatal("upgrade followed or discarded a tire settings symlink")
	}
	if got, err := os.ReadFile(manifest); err != nil || !bytes.Equal(got, original) {
		t.Fatalf("previous plugin not restored: %q, %v", got, err)
	}
	if got, err := os.Readlink(settings); err != nil || got != manifest {
		t.Fatalf("original link not restored: %q, %v", got, err)
	}
}

func TestSupraLinkPackage(t *testing.T) {
	dir := shellFixtureDir(t)
	slot := filepath.Join(dir, "Plugins", "BoostDeck")
	if err := os.MkdirAll(slot, 0755); err != nil {
		t.Fatal(err)
	}
	original := []byte("<plugin><name>BoostDeck</name></plugin>")
	if err := os.WriteFile(filepath.Join(slot, "BoostDeck.manifest"), original, 0644); err != nil {
		t.Fatal(err)
	}
	_, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink)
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
	check(filepath.Join(slot, "BoostDeck.manifest"), original)
	slot = filepath.Join(dir, "Plugins", "SupraLink")
	check(filepath.Join(slot, "gateway-ip.txt"), []byte("169.254.76.53\n"))
	files, err := bundled.ReadDir("payload/SupraLink")
	if err != nil || len(files) != 5 {
		t.Fatalf("invalid embedded payload: %v", err)
	}
	for _, f := range files {
		want, err := bundled.ReadFile("payload/SupraLink/" + f.Name())
		if err != nil {
			t.Fatal(err)
		}
		check(filepath.Join(slot, f.Name()), want)
	}
	if got, err := os.ReadDir(filepath.Dir(slot)); err != nil || len(got) != 2 {
		t.Fatal("unexpected change to another menu", err)
	}
	for _, other := range []request{{Apps: []string{"ShiftDeck"}}, {CarPlay: true}, {Apps: []string{"BoostDeck"}, Uninstall: true}, {Apps: []string{"ShiftDeck", "BoostDeck"}, Uninstall: true}, {Apps: []string{"ShiftDeck"}, Uninstall: true, CheckOnly: true}} {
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
