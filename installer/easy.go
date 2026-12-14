package main

import (
	"errors"
	"fmt"
	"io/fs"
	"strings"
)

type request struct {
	progress                            func(int, string)
	DownloadID                          string
	Apps                                []string
	Head, Gateway, Local, Fingerprint   string
	ServicePassword                     string
	EntryPassword                       string
	Fullscreen, EntryNav                bool
	Version, DisplayResolution          string
	WiFi, CheckOnly, Uninstall, CarPlay bool
	// TuningSuite adds the page of one tuning suite, "MHD+", "Bootmod3" or
	// "MG Flasher" (tuningSetting); empty for none.
	TuningSuite string
}

type outcome struct {
	State, Message, Head, Gateway, Local, Fingerprint string
	Firmware                                          string `json:",omitempty"`
	Display                                           string `json:",omitempty"`
	AppHash, CoreHash                                 string
	ReferenceMatches                                  []string
	ReferenceConflict                                 bool
	CompatibilityReport                               string `json:",omitempty"`
	ReportURL                                         string `json:",omitempty"`
	RelatedReportsURL                                 string `json:",omitempty"`
	// TuningSuite names, after a check, the suite whose page the installed SupraLink shows.
	TuningSuite string `json:",omitempty"`
}

func choose(names []string) ([]plugin, error) {
	return selectMenus(names, false)
}

func selectMenus(names []string, removal bool) ([]plugin, error) {
	available := apps
	if removal {
		available = append(append([]plugin(nil), apps...),
			plugin{name: "ExhaustFlap", connector: "120"})
	}
	var selected []plugin
	seen := map[string]bool{}
	for _, name := range names {
		if seen[name] {
			return nil, errors.New("One menu was selected twice.")
		}
		seen[name] = true
		for _, app := range available {
			if app.name == name {
				selected = append(selected, app)
				break
			}
		}
	}
	if len(selected) == 0 || len(selected) != len(names) {
		return nil, errors.New("Choose at least one available menu.")
	}
	if !removal && ((seen["MhdMaps"] && seen["Bootmod3Suite"]) ||
		(seen["MgFlasher"] && (seen["MhdMaps"] || seen["Bootmod3Suite"]))) {
		return nil, errors.New("Choose the tuning suite that matches your car: MHD+, Bootmod3, or MG Flasher.")
	}
	return selected, nil
}

type dashboardBuild struct {
	release  string
	source   fs.FS
	registry firmwareRegistry
}

func bundledBuild() dashboardBuild {
	return dashboardBuild{dashboardRelease, bundled, compatibilityRegistry}
}

func perform(in request, build dashboardBuild) (response outcome) {
	fail := func(err error) outcome { return outcome{Message: err.Error()} }
	if in.EntryNav || in.Fullscreen || in.Uninstall || len(in.Apps) != 1 || in.Apps[0] != apps[0].name {
		return fail(errors.New("This installer supports only the SupraLink dashboard."))
	}
	selection, err := installMenus(in)
	if err != nil {
		return fail(err)
	}
	if in.TuningSuite != "" && !in.CheckOnly {
		if tuningWord(in.TuningSuite) == nil {
			return fail(errors.New("Choose None, MHD+, Bootmod3 or MG Flasher as the tuning page."))
		}
		if !supportsTuning(build.source, in.TuningSuite) {
			return fail(fmt.Errorf("This dashboard release has no %s page. Choose a newer release or set Tuning page to None.", in.TuningSuite))
		}
	}
	in.normalizeAddresses()
	if _, err := usableIP(in.Gateway); err != nil {
		return fail(err)
	}
	var target endpoint
	if in.Head == "" {
		target, err = findHead(in.WiFi, in.Gateway)
		if err != nil {
			return fail(err)
		}
	} else {
		if _, err := usableIP(in.Head); err != nil {
			return fail(err)
		}
		target = endpoint{Head: in.Head, Gateway: in.Gateway, Local: in.Local}
	}
	settings := vehicleInput{registry: &build.registry, Head: target.Head, Gateway: target.Gateway, Local: target.Local,
		Fingerprint: in.Fingerprint, WiFi: in.WiFi, Version: strings.TrimSpace(in.Version),
		DisplayResolution: in.DisplayResolution, ServicePassword: in.ServicePassword}
	client, socket, observed, err := sshConnect(settings)
	if err != nil {
		if observed != "" && observed != in.Fingerprint {
			return outcome{State: "trust", Head: target.Head, Gateway: target.Gateway, Local: target.Local, Fingerprint: observed}
		}
		if in.ServicePassword == "" && observed != "" && observed == in.Fingerprint &&
			strings.Contains(err.Error(), "ssh: unable to authenticate") {
			return outcome{State: "password", Message: "The head unit did not accept an SSH key from this PC."}
		}
		return fail(fmt.Errorf("SSH could not connect to %s. Check that temporary SSH access is enabled. %w", target.Head, err))
	}
	defer client.Close()
	runner := remote{client: client, socket: socket}
	kernel, err := runner.run("uname -a", nil, 1024)
	if err != nil {
		return fail(err)
	}
	runner.split = strings.Contains(strings.ToLower(string(kernel)), "hu-jacinto")
	settings.Split = runner.split
	if in.Uninstall {
		return removeShiftDeck(runner, selection)
	}
	if in.progress != nil {
		in.progress(10, "Checking firmware and display")
	}
	result := inspect(runner, settings, checkGateway, selection...)
	defer func() { response.attachReport(result, build) }()
	if !result.Ready {
		return fail(errors.New(result.Result))
	}
	if err := checkAppLayouts(result.screen, selection); err != nil {
		return fail(err)
	}
	if in.CheckOnly {
		if err := checkConnectors(runner, selection...); err != nil {
			return fail(err)
		}
		message := fmt.Sprintf("Compatibility check passed. Gateway %s is reachable. You can install SupraLink.", target.Gateway)
		if result.Version != testedFirmware {
			message += " SupraLink is tested on " + testedFirmware + " only."
		}
		return outcome{State: "checked", Message: message, TuningSuite: installedTuning(runner)}
	}
	var chosen map[string][]byte
	if in.TuningSuite != "" {
		chosen = map[string][]byte{tuningSetting: tuningWord(in.TuningSuite)}
	}
	backup, err := installWithSettings(runner, build.source, target.Gateway, result.screen, false, in.progress, chosen, selection...)
	if err != nil {
		if backup != "" {
			return fail(fmt.Errorf("%w. Head-unit transaction folder %s", err, backup))
		}
		return fail(err)
	}
	installed := "SupraLink installed"
	if in.TuningSuite != "" {
		installed += " with the " + in.TuningSuite + " page"
	}
	return outcome{State: "installed", Message: fmt.Sprintf(
		"%s. Save your backup path: %s", installed, backup)}
}

func removeShiftDeck(runner remoteRunner, selection []plugin) outcome {
	backup, count, err := uninstall(runner, selection)
	if err != nil {
		message := err.Error()
		if backup != "" {
			message += " Transaction folder: " + backup
		}
		return outcome{Message: message}
	}
	if count == 0 {
		return outcome{State: "uninstalled", Message: "ShiftDeck is already absent."}
	}
	return outcome{State: "uninstalled", Message: "ShiftDeck removed. Restart iDrive while parked. Backup: " + backup}
}

func (in *request) normalizeAddresses() {
	in.Head = strings.TrimSpace(in.Head)
	in.Gateway = strings.TrimSpace(in.Gateway)
	if in.Gateway == "" {
		in.Gateway = "169.254.21.3"
	}
}
