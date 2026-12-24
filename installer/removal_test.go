package main

import (
	"bytes"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// Run the decision and confirmation paths on Windows too. Real shell tests
// below exercise the file operations, lock and rollback on POSIX hosts.
type removalFixture struct {
	slot, label, fault string
	writes, scripts    int
	helper             []byte
	released           bool
}

func (f *removalFixture) run(cmd string, input []byte, limit int) ([]byte, error) {
	switch {
	case cmd == "uname -a":
		if f.fault == "platform" {
			return []byte("Linux laptop"), nil
		}
		return []byte("QNX hu-omap 6.5.0 test armle"), nil
	case strings.HasPrefix(cmd, "test -d "+root+" "):
		return nil, nil
	case strings.HasPrefix(cmd, "test ! -e "+nbtappsPackage):
		if f.fault == "managed" {
			return nil, errors.New("managed")
		}
		return nil, nil
	case strings.HasPrefix(cmd, "test ! -e "+root+"/SupraLink-settings"):
		return nil, nil
	case strings.Contains(cmd, "echo present"):
		if f.fault == "link" {
			return nil, errors.New("unsafe")
		}
		if f.slot != "" && strings.Contains(cmd, "/Plugins/"+f.slot+" ") {
			return []byte("present\n"), nil
		}
		return nil, nil
	case strings.HasSuffix(cmd, ".xml"):
		return []byte(`<pluginApps><pluginApp text="` + f.label + `"/></pluginApps>`), nil
	case strings.HasSuffix(cmd, ".manifest") && strings.HasPrefix(cmd, "test -f "):
		id := "130"
		if f.slot == legacySlot {
			id = "100"
		}
		if f.fault == "wrong connector" {
			id = "111"
		}
		return []byte(fmt.Sprintf("<plugin><name>%s</name><config><dependencies><pluginAppConnector><id>%s</id></pluginAppConnector></dependencies></config></plugin>", f.slot, id)), nil
	case strings.HasSuffix(cmd, ".so"):
		if f.fault == "changed" {
			return []byte("replacement"), nil
		}
		return []byte("untagged plugin"), nil
	case strings.Contains(cmd, "supralink-release.txt"):
		if f.fault == "version" || f.fault == "stale version" {
			lib := []byte("untagged plugin")
			if f.fault == "stale version" {
				lib = []byte("stale")
			}
			return []byte("v1.2.3\n" + digest(lib)), nil
		}
		return nil, nil
	case strings.HasPrefix(cmd, "umask 077; mkdir "):
		f.writes++
		return nil, nil
	case strings.HasPrefix(cmd, "umask 077; set -C; cat > "):
		f.helper = input
		return nil, nil
	case strings.HasPrefix(cmd, "cat ") && strings.HasSuffix(cmd, fileOpsName):
		return f.helper, nil
	case strings.HasPrefix(cmd, "chmod 700 "):
		return nil, nil
	case cmd == "mkdir "+installLock:
		if f.fault == "locked" {
			return nil, errors.New("locked")
		}
		return nil, nil
	case strings.HasSuffix(cmd, " unlock "+installLock):
		f.released = true
		return nil, nil
	case cmd == "/bin/sh -s":
		f.scripts++
		if !bytes.Contains(input, []byte("apps='"+f.slot+":'")) {
			return nil, errors.New("wrong slot")
		}
		if f.fault == "disconnect" {
			return nil, errors.New("lost connection")
		}
		if f.fault == "missing receipt" {
			return nil, nil
		}
		return []byte(f.slot + "\n"), nil
	case strings.HasPrefix(cmd, "test ! -e "+root+"/Plugins/"):
		if f.fault == "readback" {
			return nil, errors.New("lost connection")
		}
		return nil, nil
	}
	return nil, fmt.Errorf("unexpected command %q", cmd)
}

func TestRemovalPreview(t *testing.T) {
	for _, tc := range []struct{ slot, label, fault, state string }{
		{"SupraLink", "SupraLink", "", "removable"},
		{legacySlot, "SupraLink", "", "removable"},
		{legacySlot, "BoostDeck", "", "absent"},
		{"", "", "", "absent"},
		{"SupraLink", "Other", "", ""},
		{"SupraLink", "SupraLink", "managed", ""},
		{"SupraLink", "SupraLink", "platform", ""},
		{"SupraLink", "SupraLink", "link", ""},
		{legacySlot, "SupraLink", "wrong connector", ""},
	} {
		f := &removalFixture{slot: tc.slot, label: tc.label, fault: tc.fault}
		got := removeSupraLink(f, request{CheckOnly: true})
		if got.State != tc.state || (got.RemovalID != "") != (tc.state == "removable") || f.writes != 0 || f.scripts != 0 {
			t.Errorf("preview %+v: %+v", tc, got)
		}
	}
	in := request{Apps: []string{"SupraLink"}, Uninstall: true}
	if !strings.Contains(perform(in, bundledBuild()).Message, "confirm removal") {
		t.Fatal("unconfirmed removal accepted")
	}
}

func TestRemovalReleaseMarker(t *testing.T) {
	// Use an untagged plugin even when packaging a previously released dashboard.
	for _, fault := range []string{"version", "stale version"} {
		f := &removalFixture{slot: "SupraLink", label: "SupraLink", fault: fault}
		target, err := inspectRemoval(f)
		if err != nil || (target.version == "v1.2.3") != (fault == "version") {
			t.Fatalf("%s: %+v %v", fault, target, err)
		}
	}
}

func TestRemovalRecheckAndVerification(t *testing.T) {
	for _, fault := range []string{"", "changed", "managed", "locked", "disconnect", "readback", "missing receipt"} {
		t.Run(fault, func(t *testing.T) {
			f := &removalFixture{slot: "SupraLink", label: "SupraLink"}
			preview := removeSupraLink(f, request{CheckOnly: true})
			f.fault = fault
			got := removeSupraLink(f, request{RemovalID: preview.RemovalID, KeepSettings: true})
			if got.BackupPath == "" {
				t.Fatal(got)
			}
			switch fault {
			case "changed", "managed", "locked":
				if f.scripts != 0 || got.State != "" || f.released != (fault != "locked") {
					t.Fatalf("invalid lock or removal: %+v", got)
				}
			case "":
				if got.State != "uninstalled" || f.scripts != 1 {
					t.Fatal(got)
				}
			default:
				if got.State != "unconfirmed" || !strings.Contains(got.Message, got.BackupPath) {
					t.Fatal(got)
				}
			}
		})
	}
}

func TestRemovalAndReinstall(t *testing.T) {
	for _, slot := range []string{"SupraLink", legacySlot} {
		for _, keep := range []bool{false, true} {
			t.Run(fmt.Sprintf("%s/keep=%v", slot, keep), func(t *testing.T) {
				dir := shellFixtureDir(t)
				runner := shellFixture{dir: dir}
				files := supraLinkSettingsFixture([]byte("road"))
				files[slot+".xml"] = []byte(`<pluginApps><pluginApp text="SupraLink"/></pluginApps>`)
				files["lib"+slot+".so"] = []byte("plugin")
				id := "100"
				if slot == "SupraLink" {
					id = "130"
					writePlugin(t, dir, legacySlot, "100", map[string][]byte{"BoostDeck.xml": []byte(`<pluginApps><pluginApp text="BoostDeck"/></pluginApps>`)})
				}
				live := writePlugin(t, dir, slot, id, files)
				preview := removeSupraLink(runner, request{CheckOnly: true})
				if preview.State != "removable" {
					t.Fatal(preview)
				}
				result := removeSupraLink(runner, request{RemovalID: preview.RemovalID, KeepSettings: keep})
				if result.State != "uninstalled" {
					t.Fatal(result)
				}
				if _, err := os.Stat(live); !os.IsNotExist(err) {
					t.Fatal("still installed", err)
				}
				for name, want := range files {
					got, err := os.ReadFile(filepath.Join(dir, filepath.Base(result.BackupPath), "old-"+slot, name))
					if err != nil || !bytes.Equal(got, want) {
						t.Fatalf("backup %s: %v", name, err)
					}
				}
				if again := removeSupraLink(runner, request{CheckOnly: true}); again.State != "absent" {
					t.Fatal("unexpected second preview", again)
				}
				if _, err := installRelease(runner, "v1.2.3", bundled, "169.254.21.3", panel{1280, 480}, false, nil, apps[0]); err != nil {
					t.Fatal(err)
				}
				for _, name := range supraLinkSettings {
					got, err := os.ReadFile(filepath.Join(dir, "Plugins", "SupraLink", name))
					if keep && (err != nil || !bytes.Equal(got, files[name])) || !keep && !os.IsNotExist(err) {
						t.Fatalf("restore %s: %v", name, err)
					}
				}
				if _, err := os.Stat(filepath.Join(dir, "SupraLink-settings")); !os.IsNotExist(err) {
					t.Fatal("stale settings", err)
				}
				if slot == "SupraLink" {
					if _, err := os.Stat(filepath.Join(dir, "Plugins", legacySlot, "BoostDeck.xml")); err != nil {
						t.Fatal(err)
					}
				}
			})
		}
	}
}

func TestRemovalRollsBackUnsafeSettings(t *testing.T) {
	dir := shellFixtureDir(t)
	live := writePlugin(t, dir, "SupraLink", "130", map[string][]byte{
		"SupraLink.xml":   []byte(`<pluginApps><pluginApp text="SupraLink"/></pluginApps>`),
		"libSupraLink.so": []byte("plugin"),
	})
	if err := os.Symlink("SupraLink.xml", filepath.Join(live, "tire-profile")); err != nil {
		t.Fatal(err)
	}
	r := shellFixture{dir: dir}
	preview := removeSupraLink(r, request{CheckOnly: true})
	result := removeSupraLink(r, request{RemovalID: preview.RemovalID, KeepSettings: true})
	if !strings.Contains(result.Message, "Cannot preserve tire-profile") {
		t.Fatal(result)
	}
	if _, err := os.Stat(filepath.Join(live, "SupraLink.manifest")); err != nil {
		t.Fatal("rollback failed", err)
	}
	for _, name := range []string{"SupraLink-settings", "GaugeDeck-install-lock"} {
		if _, err := os.Stat(filepath.Join(dir, name)); !os.IsNotExist(err) {
			t.Fatal(name, err)
		}
	}
}
