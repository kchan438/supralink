package main

import (
	"fmt"
	"regexp"
	"strings"
)

// Read-only Linux preflight adapted from the EntryNav2 desktop installer
// at the revision credited in native/entrynav/README.md. No reference fallback.
var entryBuild = regexp.MustCompile(`^[0-9]{12}$`)
var entryMode = regexp.MustCompile(`(?m)^(?:[ \t]*geometry[ \t]+|[A-Z]:)?([0-9]{3,4})[ x]([0-9]{3,4})(?:[ \tpi-]|$)`)

func entryPanel(r remoteRunner) panel {
	for _, command := range []string{"fbset -s", "cat /sys/class/graphics/fb0/modes", "cat /sys/class/drm/card0-*/modes"} {
		data, err := r.run(command, nil, 2048)
		if err != nil {
			continue
		}
		var found panel
		for _, line := range strings.Split(string(data), "\n") {
			match := entryMode.FindStringSubmatch(strings.TrimSpace(line))
			if match == nil {
				continue
			}
			size := manualPanel(match[1] + "x" + match[2])
			if found != (panel{}) && size != found {
				return panel{}
			}
			found = size
		}
		if found != (panel{}) {
			return found
		}
	}
	return panel{}
}

// Linux takes a separate path even if the user manually entered an NBTevo code.
// An incomplete fingerprint or a familiar resolution must never enable Install.
func linuxReport(r remoteRunner, kernel []byte) outcome {
	out := outcome{Message: "Linux detected. This NBT Evo package requires QNX. No changes made."}
	arm := false
	for _, field := range strings.Fields(string(kernel)) {
		if field == "armv7l" || field == "armv7" {
			arm = true
		}
	}
	if !arm {
		return out
	}
	hash := func(name string) string {
		data, err := r.run("cat /opt/hmi/lib/"+name, nil, 8<<20)
		if err != nil || len(data) == 0 {
			return ""
		}
		return digest(data)
	}
	out.AppHash, out.CoreHash = hash(appFramework), hash(coreFramework)
	if out.AppHash == "" || out.CoreHash == "" {
		out.Message = "ARM Linux detected. Could not identify both EntryNav2 frameworks. Installation is disabled."
		return out
	}
	out.Firmware = "Unknown"
	if data, err := r.run("cat /etc/version", nil, 1024); err == nil {
		if fields := strings.Fields(string(data)); len(fields) > 0 && entryBuild.MatchString(fields[0]) {
			out.Firmware = fields[0]
		}
	}
	screen := entryPanel(r)
	out.Display = screen.String()
	out.Message = "Possible EntryNav2 head unit. No verified SupraLink Linux package is available. No changes made."
	if screen != (panel{1280, 480}) {
		out.Message = "Possible EntryNav2 head unit. The experimental layout requires a confirmed 1280 × 480 display. Installation is disabled."
	}
	out.CompatibilityReport = fmt.Sprintf("Platform: ARM Linux (possible EntryNav2)\nFirmware: %s\nDisplay: %s\nAppFramework SHA-256: %s\nCoreFramework SHA-256: %s\nSupraLink in-car validation: untested", out.Firmware, out.Display, out.AppHash, out.CoreHash)
	return out
}
