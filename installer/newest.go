package main

import (
	"encoding/json"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync/atomic"
)

// By default the installer offers the newest release and the bundled dashboard
// when it is at least as new. Older saved releases and local builds are
// available only in developer mode.

// The newest release from the last GitHub lookup, kept for use at the car.
const newestFile = "newest-release.json"

// Developer mode lists and installs older releases too, for example to test an
// update from one, and local builds. Ctrl+Shift+D on the installer page turns
// it on or off. It lasts until the installer closes and is never saved.
var developer atomic.Bool

func developerMode() bool { return developer.Load() }

// An asset can be withdrawn or replaced under the same tag. Only a bundled
// dashboard may be newer than the selected GitHub release.
type releaseRef struct {
	ID, Tag string
	Empty   bool `json:",omitempty"` // A successful lookup found no installable assets.
}

func (r releaseRef) allows(asset releaseOption) bool {
	return developerMode() || !r.Empty && r.ID != "" && r.ID == asset.ID && r.Tag == asset.Tag
}

type releaseVersion struct {
	core []int
	pre  []string
}

// parseVersion reads release numbers such as v0.1.0-beta.8: numbers separated
// by dots, optionally followed by a hyphen and prerelease identifiers.
func parseVersion(tag string) (releaseVersion, bool) {
	t := strings.TrimPrefix(tag, "v")
	t, _, _ = strings.Cut(t, "+")
	core, pre, hasPre := strings.Cut(t, "-")
	var v releaseVersion
	for _, part := range strings.Split(core, ".") {
		if part == "" || len(part) > 9 || strings.Trim(part, "0123456789") != "" {
			return releaseVersion{}, false
		}
		n, _ := strconv.Atoi(part)
		v.core = append(v.core, n)
	}
	if hasPre {
		v.pre = strings.Split(pre, ".")
		for _, id := range v.pre {
			if id == "" {
				return releaseVersion{}, false
			}
		}
	}
	return v, true
}

func numeric(id string) (int, bool) {
	if id == "" || len(id) > 9 || strings.Trim(id, "0123456789") != "" {
		return 0, false
	}
	n, _ := strconv.Atoi(id)
	return n, true
}

// compareVersions orders release numbers like Semantic Versioning: missing
// numbers count as zero, and a prerelease comes before its release.
func compareVersions(a, b releaseVersion) int {
	for i := 0; i < max(len(a.core), len(b.core)); i++ {
		x, y := 0, 0
		if i < len(a.core) {
			x = a.core[i]
		}
		if i < len(b.core) {
			y = b.core[i]
		}
		if x != y {
			return compareInts(x, y)
		}
	}
	switch {
	case len(a.pre) == 0 && len(b.pre) == 0:
		return 0
	case len(a.pre) == 0:
		return 1
	case len(b.pre) == 0:
		return -1
	}
	for i := 0; i < min(len(a.pre), len(b.pre)); i++ {
		x, xNumber := numeric(a.pre[i])
		y, yNumber := numeric(b.pre[i])
		switch {
		case xNumber && yNumber && x != y:
			return compareInts(x, y)
		case xNumber != yNumber:
			if xNumber {
				return -1
			}
			return 1
		case !xNumber && a.pre[i] != b.pre[i]:
			return strings.Compare(a.pre[i], b.pre[i])
		}
	}
	return compareInts(len(a.pre), len(b.pre))
}

func compareInts(a, b int) int {
	switch {
	case a < b:
		return -1
	case a > b:
		return 1
	}
	return 0
}

// newerTag reports whether tag is a release number above current. Any release
// number is newer than none.
func newerTag(tag, current string) bool {
	v, ok := parseVersion(tag)
	if !ok {
		return false
	}
	w, ok := parseVersion(current)
	return !ok || compareVersions(v, w) > 0
}

// Equal versions and two unnumbered tags need a secondary ordering.
// Use publication time online and the asset ID for legacy offline caches.
func preferRelease(tag, current string, winsTie bool) bool {
	return newerTag(tag, current) || (winsTie && !newerTag(current, tag))
}

func (s *offlineStore) rememberNewest(r releaseOption) error {
	data, err := json.Marshal(releaseRef{ID: r.ID, Tag: r.Tag, Empty: r.ID == ""})
	if err != nil {
		return err
	}
	if err = os.MkdirAll(s.root, 0700); err != nil {
		return err
	}
	return writeCacheFile(filepath.Join(s.root, newestFile), data)
}

// latestKnown returns the newest release: the one the last GitHub lookup found,
// so "Get newest release" always selects an installable release, even after a
// release is withdrawn. Caches from installers without this file fall back to
// the highest saved release number. An empty result means the installer knows
// of no release, such as a first start without internet.
// Callers hold lookup for reading. No cache lock is needed, so the bundled
// dashboard never waits for a cache repair.
func (s *offlineStore) latestKnown() releaseRef {
	if s.unsaved != nil {
		return *s.unsaved
	}
	var remembered releaseRef
	if data, err := readLocalFile(filepath.Join(s.root, newestFile), 4096); err == nil && json.Unmarshal(data, &remembered) == nil {
		if remembered.Empty || validAssetID(remembered.ID) && remembered.Tag != "" {
			return remembered
		}
	}
	var newest releaseRef
	var bestID int64
	parent := filepath.Join(s.root, "releases")
	dirs, _ := os.ReadDir(parent)
	for _, entry := range dirs {
		id := savedReleaseID(entry)
		if id == "" {
			continue
		}
		if entry.Name() != id {
			if _, err := os.Stat(filepath.Join(parent, id)); !os.IsNotExist(err) {
				continue
			}
		}
		var meta preparedRelease
		data, err := readLocalFile(filepath.Join(parent, entry.Name(), "release.json"), 64<<10)
		if err != nil || json.Unmarshal(data, &meta) != nil || meta.Release.ID != id || meta.Release.Local ||
			!sha256Text.MatchString(meta.Release.Digest) || meta.Release.Tag == "" {
			continue
		}
		// Legacy caches have no publication order. Break ties, including
		// unnumbered tags, by numeric asset ID so only one asset is eligible.
		assetID, _ := strconv.ParseInt(id, 10, 64)
		tag := meta.Release.Tag
		if preferRelease(tag, newest.Tag, assetID > bestID) {
			newest = releaseRef{ID: id, Tag: tag}
			bestID = assetID
		}
	}
	return newest
}

// A development build of the installer bundles a dashboard named local-<digest>
// (tools/package-windows.py without --release). Like a local build, it is a
// custom version and installs in developer mode only.
func bundledIsRelease() bool {
	return dashboardRelease != "" && !strings.HasPrefix(dashboardRelease, "local-")
}

// current reports whether a release tag is not older than the newest release.
// Tags without a release number count as older once a newest release is known.
func current(tag, newest string) bool {
	if newest == "" {
		return true
	}
	v, ok := parseVersion(tag)
	w, numbered := parseVersion(newest)
	if !numbered {
		return ok || tag == newest
	}
	return ok && compareVersions(v, w) >= 0
}

func bundledCurrent(newest string) bool {
	if !bundledIsRelease() {
		return developerMode()
	}
	return developerMode() || current(dashboardRelease, newest)
}
