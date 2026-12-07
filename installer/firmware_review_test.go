package main

import (
	"net/url"
	"slices"
	"strings"
	"testing"
)

func TestSupraFirmwareProfileMatchesReportedFrameworks(t *testing.T) {
	reported := frameworkPair{
		app:  "4ce83759b1f25175237dcab1c2c6bd63dd4d60f289274d57f345685aaad60721",
		core: "3e51c85105a807815ddec7aef943816534df0649cbdead6d1fd6ccb8b8c68630",
	}
	for _, version := range []string{"NBTevo_T23235J", "NBTevo_Y23236I"} {
		if got := profiles[version]; got != reported {
			t.Errorf("%s hashes = %+v, want %+v", version, got, reported)
		}
	}
}

func TestNewProfilesMatchExistingPairs(t *testing.T) {
	for newVersion, existing := range map[string]string{
		"K17052I": "M17345I", "M17345I": "M17365I", "R19101I": "R19144I", "S19221I": "S19322I", "T23235J": "Y23236I",
	} {
		got, present := profiles["NBTevo_"+newVersion]
		want, known := profiles["NBTevo_"+existing]
		if !present || !known || got != want {
			t.Errorf("%s and %s profiles differ", newVersion, existing)
		}
	}
}

func TestT24081IUsesOrdinaryY24073JFrameworkProfile(t *testing.T) {
	const version = "NBTevo_T24081I"
	pair, present := profiles[version]
	if !present || pair != profiles["NBTevo_Y24073J"] || captureOnly[version] {
		t.Fatal("expected an installable alias of the Y24073J framework pair")
	}
}

func TestReferenceRegistryKeepsFrameworkMatchesSeparateFromInstallApproval(t *testing.T) {
	const target = "NBTevo_T24081I"
	const alias = "NBTevo_Y24073J"
	actual := compatibilityRegistry.pairs[target]
	matches := compatibilityRegistry.matchingReferences(actual)
	if !slices.Contains(matches, target) || !slices.Contains(matches, alias) {
		t.Fatalf("expected %s and %s to share a reference pair, got %v", target, alias, matches)
	}
	for _, incomplete := range []frameworkPair{
		{app: actual.app},
		{core: actual.core},
		{app: actual.app, core: compatibilityRegistry.pairs["NBTevo_T23235J"].core},
	} {
		if got := compatibilityRegistry.matchingReferences(incomplete); len(got) != 0 {
			t.Fatalf("partial or mixed pair matched %v", got)
		}
	}
	capture := compatibilityRegistry.pairs["NBTevo_J16383I"]
	if len(compatibilityRegistry.matchingReferences(capture)) == 0 || approvedFrameworkPair(capture) {
		t.Fatal("capture-only fingerprints should be recognized without granting install approval")
	}
	report := compatibilityRegistry.report(inspection{
		Version: target, screen: panel{1280, 480}, frameworks: actual,
	}, dashboardRelease)
	for _, want := range []string{actual.app, actual.core, alias, "SupraLink in-car validation: untested"} {
		if !strings.Contains(report, want) {
			t.Errorf("report missing %q: %s", want, report)
		}
	}
}

func TestSupraDashboardPreflightAndReporting(t *testing.T) {
	const target = "NBTevo_T24081I"
	const other = "NBTevo_T23235J"
	targetApp, targetCore := []byte("target app"), []byte("target core")
	otherApp, otherCore := []byte("other app"), []byte("other core")
	for version, pair := range map[string]frameworkPair{
		target: {digest(targetApp), digest(targetCore)},
		other:  {digest(otherApp), digest(otherCore)},
	} {
		prior, ref := profiles[version], compatibilityRegistry.pairs[version]
		profiles[version], compatibilityRegistry.pairs[version] = pair, pair
		t.Cleanup(func() { profiles[version], compatibilityRegistry.pairs[version] = prior, ref })
	}
	for _, tc := range []struct {
		name, version    string
		app, core        []byte
		display          string
		ready, canReport bool
		wantMessage      string
	}{
		// SupraLink installs on any iDrive 6 software; only the display decides.
		{"tested firmware", target, targetApp, targetCore, "1280", true, true, "ready"},
		{"known label with another pair", target, otherApp, otherCore, "1280", true, true, "ready"},
		{"new label with the tested pair", "NBTevo_Z24000I", targetApp, targetCore, "1280", true, true, "ready"},
		{"other Supra firmware", other, otherApp, otherCore, "1280", true, true, "ready"},
		{"wrong display", target, targetApp, targetCore, "960", false, true, "1280"},
		{"unknown mixed pair", "NBTevo_Z24000I", targetApp, otherCore, "1280", true, true, "ready"},
		{"missing core", target, targetApp, nil, "1280", false, false, coreFramework},
	} {
		t.Run(tc.name, func(t *testing.T) {
			f := compatibilityFixture{identifyOnly: identifyOnly{tc.version, t}, app: tc.app, core: tc.core, display: "- resolution: x=" + tc.display + ", y=480"}
			in := vehicleInput{Head: "169.254.21.10", Gateway: "169.254.21.3"}
			result := inspect(f, in, func(_, _ string) (string, error) {
				if !tc.ready {
					t.Fatal("ran gateway check before approval")
				}
				return in.Head, nil
			}, plugin{name: "SupraLink"})
			if result.Ready != tc.ready || !strings.Contains(result.Result, tc.wantMessage) {
				t.Fatalf("%+v", result)
			}
			var out outcome
			out.attachReport(result, bundledBuild())
			if out.Firmware != tc.version || out.Display != result.Display {
				t.Fatalf("vehicle details lost in response: %+v", out)
			}
			if (out.ReportURL != "") != tc.canReport || (out.RelatedReportsURL != "") != tc.canReport {
				t.Fatalf("unexpected report links %+v", out)
			}
			if tc.canReport {
				form, err := url.Parse(out.ReportURL)
				if err != nil {
					t.Fatal(err)
				}
				q := form.Query()
				if q.Get("firmware") != tc.version || q.Get("appframework_sha256") != digest(tc.app) || q.Get("coreframework_sha256") != digest(tc.core) || q.Get("display") != result.Display || q.Get("template") != "supra-firmware.yml" {
					t.Fatalf("incorrect prefilled report %s", form)
				}
			}
		})
	}
}

func TestParkedResultAppliesOnlyToTestedBuildPairAndDisplay(t *testing.T) {
	saved := dashboardRelease
	t.Cleanup(func() { dashboardRelease = saved })
	dashboardRelease = "v-test"
	const version = "NBTevo_T24081I"
	pair := compatibilityRegistry.pairs[version]
	row := supraValidation{Firmware: version, Display: "1280 × 480", Release: "v-test", App: pair.app, Core: pair.core,
		Status: "partially working", Features: "Transmission temperature unavailable", Evidence: "issue #100"}
	registry := compatibilityRegistry
	registry.SupraValidation = []supraValidation{row}
	result := inspection{Version: version, screen: panel{1280, 480}, frameworks: pair}
	if text := registry.report(result, dashboardRelease); !strings.Contains(text, row.Features) || !strings.Contains(text, row.Evidence) {
		t.Fatal(text)
	}
	for _, change := range []func(*supraValidation){
		func(v *supraValidation) { v.Release = "older" }, func(v *supraValidation) { v.Core = pair.app }, func(v *supraValidation) { v.Display = "960 × 480" },
	} {
		changed := row
		change(&changed)
		registry.SupraValidation[0] = changed
		if text := registry.report(result, dashboardRelease); strings.Contains(text, row.Features) {
			t.Fatal(text)
		}
	}
}
