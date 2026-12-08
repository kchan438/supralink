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
	if err != nil || len(entries) != 2 || entries[0].Name() != "BoostDeck" || entries[1].Name() != "tools" {
		t.Fatalf("unexpected dashboard package contents: %v, %v", entries, err)
	}
	for _, in := range []request{{Apps: []string{"ID6FullBoostDeck"}}, {Apps: []string{"HudTest"}},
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
			slot := filepath.Join(dir, "Plugins", "BoostDeck")
			if err := os.MkdirAll(slot, 0755); err != nil {
				t.Fatal(err)
			}
			if err := os.WriteFile(filepath.Join(slot, "BoostDeck.manifest"), []byte("<plugin><name>BoostDeck</name></plugin>"), 0644); err != nil {
				t.Fatal(err)
			}
			settings := map[string][]byte{
				"tire-profile":    prefs,
				"supralink.prefs": {0x06, 1, 0, 0},
				"bar-colors":      {2, 0, 0, 0},
				"value-display":   {1, 0, 0, 0},
				"peak-markers":    {0, 0, 0, 0},
				"warning-limits":  []byte("persisted warning limits"),
			}
			for file, contents := range settings {
				if err := os.WriteFile(filepath.Join(slot, file), contents, 0600); err != nil {
					t.Fatal(err)
				}
			}
			stale := []string{"supralink.prefs.tmp", "tire-profile.aBc123", "warning-limits.aBc123", "bar-colors.tmp", "value-display.tmp", "peak-markers.tmp"}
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
			for _, base := range []string{slot, filepath.Join(dir, filepath.Base(tx), "old-BoostDeck")} {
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
	slot := filepath.Join(dir, "Plugins", "BoostDeck")
	if err := os.MkdirAll(slot, 0755); err != nil {
		t.Fatal(err)
	}
	manifest := filepath.Join(slot, "BoostDeck.manifest")
	const original = "<plugin><name>BoostDeck</name></plugin>"
	if err := os.WriteFile(manifest, []byte(original), 0644); err != nil {
		t.Fatal(err)
	}
	settings := filepath.Join(slot, "tire-profile")
	if err := os.Symlink(manifest, settings); err != nil {
		t.Fatal(err)
	}
	if _, err := install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, apps[0]); err == nil {
		t.Fatal("upgrade followed or discarded a tire settings symlink")
	}
	if got, err := os.ReadFile(manifest); err != nil || string(got) != original {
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
	check(filepath.Join(dir, filepath.Base(tx), "old-BoostDeck", "BoostDeck.manifest"), original)
	check(filepath.Join(slot, "gateway-ip.txt"), []byte("169.254.76.53\n"))
	files, err := bundled.ReadDir("payload/BoostDeck")
	if err != nil || len(files) != 6 {
		t.Fatalf("invalid embedded payload: %v", err)
	}
	for _, f := range files {
		want, err := bundled.ReadFile("payload/BoostDeck/" + f.Name())
		if err != nil {
			t.Fatal(err)
		}
		check(filepath.Join(slot, f.Name()), want)
	}
	if got, err := os.ReadDir(filepath.Dir(slot)); err != nil || len(got) != 1 {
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
