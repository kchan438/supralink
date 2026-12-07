package main

import (
	"errors"
	"fmt"
	"strings"
)

const fullRuntime = "ID6LibraryLab"

// Full-screen entries have their own connectors. Each launches the renderer in
// ID6LibraryLab, including the entries which carry their own diagnostic worker.
var fullMenus = []plugin{
	{"ID6FullBoostDeck", "", "231"}, {"ID6FullShiftDeck", "", "232"},
	{"ID6FullEngineCodes", "", "234"}, {"ID6FullRoadJet", "", "235"},
	{"ID6FullBEAMer", "", "236"}, {"ID6FullLaunchDeck", "", "237"},
	{"ID6FullWarmDeck", "", "238"}, {"ID6FullMhdMaps", "", "233"},
	{"ID6FullBootmod3Suite", "bootmod3-qnx", "239"},
	{"ID6FullMgFlasher", "mgflasher-qnx", "240"},
	{"ID6FullXDriveControl", "xdrive-control-qnx", "241"},
	{"ID6FullHybridDeck", "hybriddeck-collector-qnx", "242"},
}

var runtimeWorkers = []string{"id6-library-fullscreen-qnx", "beamer-qnx", "boostdeck-collector-qnx",
	"engine-codes-qnx", "exhaust-flap-worker-qnx", "mhd-maps-qnx", "road-jet-qnx",
	"shift-deck-qnx", "warmdeck-collector-qnx"}

func installMenus(in request) ([]plugin, error) {
	if in.CarPlay || in.WiFi || (in.Uninstall && (in.CheckOnly || in.Fullscreen)) {
		return nil, errors.New("Choose one supported wired installer operation.")
	}
	if in.Uninstall {
		if len(in.Apps) != 1 || in.Apps[0] != "ShiftDeck" {
			return nil, errors.New("Choose Remove ShiftDeck to remove the standalone menu.")
		}
		return choose(in.Apps)
	}
	seen := make(map[string]bool)
	var chosen []plugin
	for _, name := range in.Apps {
		if seen[name] {
			return nil, errors.New("One menu was selected twice.")
		}
		seen[name] = true
		switch name {
		case apps[0].name, "HudTest":
			app, err := choose([]string{name})
			if err != nil {
				return nil, err
			}
			chosen = append(chosen, app[0])
		case "MhdMaps", "Bootmod3Suite", "MgFlasher", "XDriveControl", "HybridDeck":
			if in.Fullscreen {
				continue
			}
			fallthrough
		default:
			return nil, fmt.Errorf("Menu %q is unavailable for this operation.", name)
		}
	}
	if in.Fullscreen {
		tuners := 0
		chosen = append(chosen, plugin{fullRuntime, runtimeWorkers[0], ""})
		for _, app := range fullMenus {
			name := strings.TrimPrefix(app.name, "ID6Full")
			switch name {
			case "MhdMaps", "Bootmod3Suite", "MgFlasher":
				if !seen[name] {
					continue
				}
				tuners++
			case "HybridDeck", "XDriveControl":
				if !seen[name] {
					continue
				}
			}
			chosen = append(chosen, app)
		}
		if tuners > 1 {
			return nil, errors.New("Choose one full-screen tuning suite.")
		}
	}
	if len(chosen) == 0 {
		return nil, errors.New("Choose SupraLink or HUD Gauges.")
	}
	return chosen, nil
}

// The firmware SupraLink and HUD Gauges are tested on.
const testedFirmware = "NBTevo_T24081I"

// SupraLink needs a 1280 × 480 display and installs on any iDrive 6 software.
// HUD Gauges still targets the tested firmware only.
func customTarget(version string, screen panel, selection []plugin) error {
	for _, app := range selection {
		switch {
		case app.name == apps[0].name && screen != (panel{1280, 480}):
			return errors.New("SupraLink is laid out for a 1280 × 480 display.")
		case app.name == "HudTest" && (version != testedFirmware || screen != (panel{1280, 480})):
			return errors.New("This dashboard targets " + testedFirmware + " with a 1280 × 480 display.")
		}
	}
	return nil
}

// onlySupraLink reports whether SupraLink is the one dashboard selected.
func onlySupraLink(selection []plugin) bool {
	for _, app := range selection {
		if app.name != apps[0].name {
			return false
		}
	}
	return len(selection) > 0
}
