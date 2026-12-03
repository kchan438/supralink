package main

import (
	_ "embed"
	"encoding/json"
	"fmt"
	"net/url"
	"sort"
	"strings"
)

//go:embed installer-profiles.json
var profileData []byte

var profiles, captureOnly = readProfiles(profileData)

func readProfiles(data []byte) (map[string]frameworkPair, map[string]bool) {
	var rows map[string]struct {
		App, Core   string
		CaptureOnly bool `json:"capture_only"`
	}
	if err := json.Unmarshal(data, &rows); err != nil {
		panic(err)
	}
	pairs := make(map[string]frameworkPair, len(rows))
	pending := make(map[string]bool)
	for version, row := range rows {
		pairs[version] = frameworkPair{row.App, row.Core}
		if row.CaptureOnly {
			pending[version] = true
		}
	}
	return pairs, pending
}

// The installer uses one native payload. Two exact framework matches identify
// an approved ABI even when the vehicle reports a different firmware label.
func approvedFrameworkPair(actual frameworkPair) bool {
	for version, pair := range profiles {
		if !captureOnly[version] && pair == actual {
			return true
		}
	}
	return false
}

//go:embed compatibility-registry.json
var compatibilityData []byte

var compatibilityRegistry = readCompatibilityRegistry(compatibilityData)

// The packager identifies a tagged release or the exact local payload.
var dashboardRelease string

type supraValidation struct {
	Release  string
	App      string
	Core     string
	Features string
	Firmware string
	Display  string
	Status   string
	Evidence string
}

type firmwareRegistry struct {
	SchemaVersion   int               `json:"schema_version"`
	References      json.RawMessage   `json:"reference_profiles"`
	SupraValidation []supraValidation `json:"supra_validation"`
	pairs           map[string]frameworkPair
}

func readCompatibilityRegistry(data []byte) firmwareRegistry {
	var registry firmwareRegistry
	if err := json.Unmarshal(data, &registry); err != nil {
		panic(err)
	}
	if registry.SchemaVersion != 1 {
		panic("unsupported firmware compatibility registry schema")
	}
	registry.pairs, _ = readProfiles(registry.References)
	return registry
}

func (registry firmwareRegistry) matchingReferences(actual frameworkPair) []string {
	if actual.app == "" || actual.core == "" {
		return nil
	}
	var matches []string
	for version, pair := range registry.pairs {
		if pair == actual {
			matches = append(matches, version)
		}
	}
	sort.Strings(matches)
	return matches
}

func (registry firmwareRegistry) conflicts(result inspection) bool {
	expected, known := registry.pairs[result.Version]
	return known && result.frameworks.app != "" && result.frameworks.core != "" && expected != result.frameworks
}

func (registry firmwareRegistry) report(result inspection) string {
	if result.Version == "" {
		return ""
	}
	match := "No exact pair in the reference registry"
	if result.frameworks.app == "" || result.frameworks.core == "" {
		match = "Incomplete fingerprint"
	} else if matches := registry.matchingReferences(result.frameworks); len(matches) > 0 {
		match = strings.Join(matches, ", ")
		if _, known := registry.pairs[result.Version]; !known {
			match += " (new firmware label)"
		}
	}
	if registry.conflicts(result) {
		match += " (conflicts with the recorded pair for " + result.Version + ")"
	}
	status := "No in-car result recorded for this release and configuration"
	for _, v := range registry.SupraValidation {
		if v.Firmware != result.Version || v.Display != result.screen.String() {
			continue
		}
		if dashboardRelease != "" && v.Release == dashboardRelease && v.App != "" && v.Core != "" &&
			(frameworkPair{v.App, v.Core}) == result.frameworks {
			status = strings.TrimSpace(v.Status + " " + v.Features + " " + v.Evidence)
			break
		}
		if v.Status == "untested" && registry.pairs[v.Firmware] == result.frameworks {
			status = "untested"
		}
	}
	release := dashboardRelease
	if release == "" {
		release = "development build"
	}
	display := result.Display
	if display == "" {
		display = result.screen.String()
	}
	return fmt.Sprintf("Firmware: %s\nDisplay: %s\nSupraLink build: %s\nAppFramework SHA-256: %s\nCoreFramework SHA-256: %s\niDriveDeck reference match: %s\nSupraLink in-car validation: %s",
		result.Version, display, release, result.frameworks.app, result.frameworks.core, match, status)
}

func (response *outcome) attachReport(result inspection) {
	response.CompatibilityReport = compatibilityRegistry.report(result)
	if result.Version == "" || result.frameworks.app == "" || result.frameworks.core == "" {
		return
	}
	const issues = "https://github.com/kchan438/supralink/issues"
	form := url.Values{
		"template": {"supra-firmware.yml"}, "title": {"[Firmware] " + result.Version},
		"firmware": {result.Version}, "appframework_sha256": {result.frameworks.app},
		"coreframework_sha256": {result.frameworks.core},
	}
	if result.Display != "" && result.screen != (panel{}) {
		form.Set("display", result.Display)
	}
	if dashboardRelease != "" {
		form.Set("supralink_build", dashboardRelease)
	}
	response.ReportURL = issues + "/new?" + form.Encode()
	response.RelatedReportsURL = issues + "?q=" + url.QueryEscape("is:issue in:body "+
		result.Version+" "+result.frameworks.app+" "+result.frameworks.core)
}
