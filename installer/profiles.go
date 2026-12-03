package main

import (
	_ "embed"
	"encoding/json"
	"fmt"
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

type supraValidation struct {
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

func (registry firmwareRegistry) report(result inspection) string {
	if result.Version == "" {
		return ""
	}
	match := "No exact pair in the reference registry"
	if result.frameworks.app == "" || result.frameworks.core == "" {
		match = "Incomplete fingerprint"
	} else if matches := registry.matchingReferences(result.frameworks); len(matches) > 0 {
		match = strings.Join(matches, ", ")
	}
	status := "No in-car result recorded for this configuration"
	for _, validation := range registry.SupraValidation {
		if validation.Firmware == result.Version && validation.Display == result.screen.String() &&
			registry.pairs[validation.Firmware] == result.frameworks && result.frameworks.app != "" {
			status = validation.Status
			break
		}
	}
	return fmt.Sprintf("Firmware: %s\nDisplay: %s\nAppFramework SHA-256: %s\nCoreFramework SHA-256: %s\niDriveDeck reference match: %s\nSupraLink in-car validation: %s",
		result.Version, result.screen.String(), result.frameworks.app, result.frameworks.core, match, status)
}
