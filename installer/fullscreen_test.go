package main

import (
	"bytes"
	"encoding/json"
	"encoding/xml"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"slices"
	"strings"
	"testing"
)

// When the packager stages a dashboard-only payload, these tests still verify
// the manifests and worker files of the archived multi-menu release in source.
func archivedInstallerSource() fs.FS {
	dir := os.Getenv("SUPRALINK_TEST_SOURCE_DIR")
	if dir == "" {
		dir = "."
	}
	return os.DirFS(dir)
}

func TestReleaseSelections(t *testing.T) {
	assets := archivedInstallerSource()
	for _, r := range []request{
		{Apps: []string{"ID6LibraryLab"}}, {Apps: []string{"MhdMaps"}},
		{Fullscreen: true, Apps: []string{"MhdMaps", "Bootmod3Suite"}},
		{Fullscreen: true, Apps: []string{"HudTest", "HudTest"}},
		{Fullscreen: true, Uninstall: true}, {Apps: []string{"HudTest"}, Uninstall: true},
	} {
		if _, err := installMenus(r); err == nil {
			t.Fatalf("unexpectedly accepted %+v", r)
		}
	}
	for _, suite := range []string{"MhdMaps", "Bootmod3Suite", "MgFlasher"} {
		selected, err := installMenus(request{Fullscreen: true, Apps: []string{suite, "HybridDeck", "XDriveControl"}})
		if err != nil || len(selected) != 11 {
			t.Fatalf("%s selection: %v (%v)", suite, selected, err)
		}
		if !slices.ContainsFunc(selected, func(p plugin) bool { return p.name == "ID6Full"+suite }) {
			t.Fatal("missing tuning suite", suite)
		}
		for _, screen := range []panel{{800, 480}, {960, 480}, {1280, 480}, {1440, 540}, {1920, 720}} {
			if err := customTarget("NBTevo_Y24073J", screen, selected); err != nil {
				t.Fatal(err)
			}
			connectors := map[string]bool{}
			for _, app := range selected {
				files, err := app.payloadFiles(assets, screen, "169.254.21.3")
				if err != nil {
					t.Fatal(screen, app, err)
				}
				if app.name == fullRuntime {
					if len(files) != len(runtimeWorkers)+4 || string(files["panel.txt"]) != fmt.Sprintf("%dx%d\n", screen.width, screen.height) ||
						string(files["screen-size.txt"]) != fmt.Sprintf("%d %d\n", screen.width, screen.height) {
						t.Fatal("unexpected renderer files or dimensions", screen)
					}
					for _, n := range []string{"library-usb-update-qnx", "update-key.der", "ID6LibraryLab.manifest"} {
						if _, present := files[n]; present {
							t.Fatal("updater included", n)
						}
					}
					continue
				}
				var m manifest
				if xml.Unmarshal(files[app.name+".manifest"], &m) != nil || m.Name != app.name || m.Connector != app.connector || connectors[m.Connector] {
					t.Fatal("unexpected manifest or connector", app)
				}
				connectors[m.Connector] = true
				if !bytes.Contains(files[app.name+".xml"], []byte(`applicationType="VehicleInformation"`)) {
					t.Fatal("missing My Vehicle entry", app)
				}
			}
		}
		script := string(publicationScript("/fixture", selected...))
		if strings.Contains(script, " SupraLink:") || strings.Contains(script, " HudTest:") {
			t.Fatal("full-screen transaction touched a custom slot")
		}
	}
	custom, err := installMenus(request{Apps: []string{"SupraLink", "HudTest"}})
	if err != nil || len(custom) != 2 || customTarget("NBTevo_T24081I", panel{1280, 480}, custom) != nil ||
		customTarget("NBTevo_T24081I", panel{1920, 720}, custom) == nil || customTarget("NBTevo_Y24073J", panel{1280, 480}, custom) == nil ||
		customTarget("NBTevo_Y24073J", panel{1280, 480}, custom[:1]) != nil || customTarget("NBTevo_Y24073J", panel{1920, 720}, custom[:1]) == nil {
		t.Fatal("unexpected Supra target selection", custom, err)
	}
	for _, app := range custom {
		if _, err := app.payloadFiles(assets, panel{1280, 480}, "169.254.21.3"); err != nil {
			t.Fatal(app, err)
		}
	}
}

func TestReleaseEntryNav(t *testing.T) {
	req := request{EntryNav: true, Head: "169.254.12.34", EntryPassword: "fixture", Fingerprint: "known-host", CheckOnly: true}
	for _, name := range []string{"BoostDeck", "ShiftDeck", "WarmDeck", "LaunchDeck", "EngineCodes", "RoadJet",
		"BEAMer", "MhdMaps", "MgFlasher", "Bootmod3Suite", "HybridDeck", "XDriveControl"} {
		req.Apps = []string{name}
		data, err := entryPayload(req)
		var wire request
		if err != nil || json.Unmarshal(data, &wire) != nil || !wire.EntryNav || !wire.CheckOnly ||
			wire.DisplayResolution != "1280x480" || wire.Fingerprint != req.Fingerprint || wire.EntryPassword != req.EntryPassword ||
			wire.Head != req.Head || !slices.Equal(wire.Apps, req.Apps) {
			t.Fatal("incorrect EntryNav2 request for", name, err)
		}
	}
	for _, names := range [][]string{{}, {"HudTest"}, {"MhdMaps", "MgFlasher"}, {"ID6LibraryLab"}, {"BoostDeck", "BoostDeck"}} {
		req.Apps = names
		if _, err := entryPayload(req); err == nil {
			t.Fatal("unexpected EntryNav2 selection", names)
		}
	}
}

func TestSupraLinkFullTransaction(t *testing.T) {
	dir := shellFixtureDir(t)
	fixture := shellFixture{dir: dir}
	for _, plan := range []request{
		{Fullscreen: true, Apps: []string{"SupraLink", "HudTest", "MhdMaps"}},
		{Fullscreen: true, Apps: []string{"Bootmod3Suite"}},
	} {
		selected, err := installMenus(plan)
		if err != nil {
			t.Fatal(err)
		}
		tx, err := install(fixture, archivedInstallerSource(), "169.254.21.3", panel{1280, 480}, false, selected...)
		if err != nil {
			t.Fatal(err)
		}
		if slices.Contains(plan.Apps, "Bootmod3Suite") {
			if _, err := os.Stat(filepath.Join(dir, filepath.Base(tx), "old-ID6FullMhdMaps")); err != nil {
				t.Fatal("previous tuning suite backup", err)
			}
		}
	}
	for _, name := range []string{"SupraLink", "HudTest", "ID6FullBoostDeck", "ID6FullBootmod3Suite"} {
		if _, err := os.Stat(filepath.Join(dir, "Plugins", name, name+".manifest")); err != nil {
			t.Fatal(name, err)
		}
	}
}
