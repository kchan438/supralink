package main

import (
	"fmt"
	"strings"
	"testing"
)

type entryFixture struct {
	t     *testing.T
	files map[string]string
}

func (e entryFixture) run(cmd string, input []byte, limit int) ([]byte, error) {
	value, ok := e.files[cmd]
	if !ok || input != nil || limit <= 0 || limit > 8<<20 {
		e.t.Fatalf("unexpected operation %q", cmd)
	}
	if value == "" {
		return nil, fmt.Errorf("unavailable")
	}
	return []byte(value), nil
}

func TestLinuxReport(t *testing.T) {
	kernel := []byte("Linux hu 3.0 #1 armv7l GNU/Linux")
	files := map[string]string{
		"cat /opt/hmi/lib/libAppFramework.A.so":  "app",
		"cat /opt/hmi/lib/libCoreFramework.A.so": "core",
		"cat /etc/version":                       "202402191339 private info",
		"fbset -s":                               "  geometry 1280 480 1280 480 32",
		"cat /sys/class/graphics/fb0/modes":      "",
		"cat /sys/class/drm/card0-*/modes":       "",
	}
	r := entryFixture{t, files}
	out := linuxReport(r, kernel)
	if out.State != "" || out.Firmware != "202402191339" || out.Display != "1280 × 480" ||
		out.AppHash != digest([]byte("app")) || out.CoreHash != digest([]byte("core")) ||
		!strings.Contains(out.Message, "No verified") || strings.Contains(out.CompatibilityReport, "private") {
		t.Fatalf("unexpected Linux report: %+v", out)
	}
	files["fbset -s"] = ""
	files["cat /etc/version"] = "untrusted-record"
	files["cat /sys/class/drm/card0-*/modes"] = "U:800x480p-60\n"
	if out = linuxReport(r, kernel); out.Display != "800 × 480" || out.Firmware != "Unknown" || out.State != "" {
		t.Fatalf("unexpected compact display result: %+v", out)
	}
	files["cat /sys/class/drm/card0-*/modes"] += "1280x480\n"
	if p := entryPanel(r); p != (panel{}) {
		t.Fatalf("ambiguous modes: %v", p)
	}
	delete(files, "cat /etc/version")
	files["cat /opt/hmi/lib/libCoreFramework.A.so"] = ""
	if out = linuxReport(r, kernel); out.State != "" || out.CompatibilityReport != "" || !strings.Contains(out.Message, "both") {
		t.Fatal("incomplete fingerprint accepted")
	}
	if linuxReport(entryFixture{t, nil}, []byte("Linux other x86_64")).State != "" {
		t.Fatal("accepted non-ARM Linux")
	}
}
