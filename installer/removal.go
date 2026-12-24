package main

import (
	"crypto/rand"
	"encoding/hex"
	"encoding/xml"
	"errors"
	"fmt"
	"regexp"
	"strings"

	"golang.org/x/crypto/ssh"
)

// Earlier Windows installers did not write release metadata. These SHA-256
// values are for the plugin library in each tagged installer/payload directory.
// A match labels the preview only. Never use a release label to select a path.
var pluginVersions = map[string]string{
	"85277accb69dd53ed31ad94e09f5488699bec0e2d2cf7a791881747a0fbc5939": "v0.1.0-beta.1",
	"1a67d5eb8c3a9a6f5f4682a93a5bffc3a3f19d89b91c49bd4a1f194b5e2b7065": "v0.1.0-beta.2",
	"d6b9f37c1e475ec2952592d7c3cd2b33b6547e1d35ac11f5f5ecfa4c136acd2f": "v0.1.0-beta.3 or beta.4",
	"25264d2ee29207d95761cbf2049b4fd391cdf91795d6bcd24ef725a82ba0efc2": "v0.1.0-beta.5",
	"3851401db9e41848db9d5c30e0bc6bf46c805ee4934e0d0f4a33ced28ecbbd18": "v0.1.0-beta.6",
	"cccc84501faa4be481be2eed4a8d98e996e72fe08bee8e608fe4fef7d53a8f19": "v0.1.0-beta.7",
	"c15128724ebbbb71cf62fe2f3486f98d1147c08870ee319302d8a9c700a16b1e": "v0.1.0-beta.8",
	"7b9d1eeeb7bb33ae7b1bd25fde0d8c38fc29c747e203d6185bda62cb3ee782a0": "v0.1.0-beta.9",
}

var releaseName = regexp.MustCompile(`^v?[0-9]+\.[0-9]+\.[0-9]+[a-zA-Z0-9.+_-]{0,80}$`)

type removalTarget struct{ slot, version, id string }

func removalHost(r remoteRunner) error {
	info, err := r.run("uname -a", nil, 1024)
	if err != nil || !isNBTPlatform(info) || strings.Fields(string(info))[1] != "hu-omap" {
		return errors.New("Could not verify the QNX 6.5 ARM HMI node.")
	}
	if _, err := r.run("test -d "+root+" && test ! -L "+root+" && test -w "+root+" && test ! -L "+root+"/Plugins && { test ! -e "+root+"/Plugins || test -d "+root+"/Plugins; }", nil, 128); err != nil {
		return errors.New("The writable ID5 plugin directory is unavailable.")
	}
	return nil
}

func inspectRemoval(r remoteRunner) (removalTarget, error) {
	var target removalTarget
	if _, err := r.run("test ! -e "+nbtappsPackage+" && test ! -L "+nbtappsPackage, nil, 128); err != nil {
		return target, errors.New("Cannot rule out an NBTApps installation. Remove managed copies in NBTApps.")
	}
	for _, slot := range []string{"SupraLink", legacySlot} {
		dir := root + "/Plugins/" + slot
		present, err := r.run("test ! -L "+dir+" && { if test -e "+dir+"; then test -d "+dir+" && echo present; fi; }", nil, 64)
		if err != nil {
			return target, fmt.Errorf("Cannot verify the %s directory.", slot)
		}
		if len(present) == 0 {
			continue
		}
		if strings.TrimSpace(string(present)) != "present" {
			return target, errors.New("Unexpected plugin directory response.")
		}
		read := func(name string, limit int) ([]byte, error) {
			p := dir + "/" + name
			return r.run("test -f "+p+" && test ! -L "+p+" && cat "+p, nil, limit)
		}
		layout, err := read(slot+".xml", 4<<20)
		var description struct {
			XMLName xml.Name `xml:"pluginApps"`
			Apps    []struct {
				Text string `xml:"text,attr"`
			} `xml:"pluginApp"`
		}
		if err != nil || xml.Unmarshal(layout, &description) != nil || len(description.Apps) != 1 {
			return target, fmt.Errorf("Cannot verify the %s menu layout.", slot)
		}
		if slot == legacySlot && description.Apps[0].Text == "BoostDeck" {
			continue
		}
		connector := "130"
		if slot == legacySlot {
			connector = "100"
		}
		raw, err := read(slot+".manifest", 65536)
		var m struct {
			XMLName xml.Name `xml:"plugin"`
			manifest
		}
		if description.Apps[0].Text != "SupraLink" || err != nil || xml.Unmarshal(raw, &m) != nil || m.Name != slot || strings.TrimSpace(m.Connector) != connector {
			return target, fmt.Errorf("The %s menu does not match a SupraLink installation.", slot)
		}
		if target.slot != "" {
			return target, errors.New("Both standalone and legacy SupraLink are present. Inspect both folders before removing either.")
		}
		lib, err := read("lib"+slot+".so", 32<<20)
		if err != nil || len(lib) == 0 {
			return target, fmt.Errorf("Cannot verify the %s plugin library.", slot)
		}
		hash := digest(lib)
		version := pluginVersions[hash]
		if version == "" && slot == "SupraLink" {
			marker := dir + "/supralink-release.txt"
			data, err := r.run("test ! -L "+marker+" && { test ! -e "+marker+" || { test -f "+marker+" && cat "+marker+"; }; }", nil, 256)
			if err != nil {
				return target, errors.New("Cannot read the SupraLink release file.")
			}
			if parts := strings.Fields(string(data)); len(parts) == 2 && releaseName.MatchString(parts[0]) && parts[1] == hash {
				version = parts[0]
			}
		}
		if version == "" {
			version = "unknown version"
		}
		target = removalTarget{slot, version, digest([]byte(slot + digest(raw) + digest(layout) + hash + version))}
	}
	if target.slot != "" {
		if _, err := r.run("test ! -e "+root+"/SupraLink-settings && test ! -L "+root+"/SupraLink-settings", nil, 128); err != nil {
			return target, errors.New("Saved settings already exist. Check for a previous uninstall before proceeding.")
		}
	}
	return target, nil
}

func removeSupraLink(r remoteRunner, in request) (out outcome) {
	progress := in.progress
	if progress == nil {
		progress = func(int, string) {}
	}
	progress(10, "Checking the installed dashboard")
	if err := removalHost(r); err != nil {
		return outcome{Message: err.Error()}
	}
	if in.CheckOnly {
		target, err := inspectRemoval(r)
		if err != nil {
			return outcome{Message: err.Error()}
		}
		if target.slot == "" {
			return outcome{State: "absent", Message: "SupraLink is not installed. Nothing was changed."}
		}
		location := "standalone folder"
		if target.slot == legacySlot {
			location = "legacy BoostDeck folder. Removing it will not restore BoostDeck"
		}
		return outcome{State: "removable", RemovalID: target.id, Message: fmt.Sprintf("SupraLink (%s) in the %s.", target.version, location)}
	}
	if in.RemovalID == "" {
		return outcome{Message: "Check SupraLink before removing it."}
	}
	var nonce [8]byte
	if _, err := rand.Read(nonce[:]); err != nil {
		return outcome{Message: err.Error()}
	}
	tx := root + "/GaugeDeck-" + hex.EncodeToString(nonce[:])
	fail := func(err error) outcome {
		return outcome{Message: err.Error() + ". Transaction folder: " + tx, BackupPath: tx}
	}
	progress(25, "Preparing the backup folder")
	if _, err := r.run("umask 077; mkdir "+tx, nil, 512); err != nil {
		return outcome{Message: "Could not prepare the backup folder. " + err.Error()}
	}
	if err := stageFileOps(r, tx); err != nil {
		return fail(err)
	}

	// Hold the common installer lock while rechecking the exact preview. The
	// transaction shell takes over the lock and owns rollback from that point.
	if _, err := r.run("mkdir "+installLock, nil, 512); err != nil {
		return fail(fmt.Errorf("Could not acquire the install lock. Check for an active or interrupted operation: %w", err))
	}
	handedOff := false
	defer func() {
		if !handedOff {
			if _, err := r.run(tx+"/"+fileOpsName+" unlock "+installLock, nil, 512); err != nil {
				out.Message += " Could not release the install lock. Inspect it before retrying."
			}
		}
	}()
	progress(40, "Rechecking the confirmed installation")
	target, err := inspectRemoval(r)
	if err != nil {
		return fail(err)
	}
	if target.id != in.RemovalID {
		return fail(errors.New("The installation changed. Check SupraLink again"))
	}
	progress(65, "Backing up SupraLink and verifying removal")
	script := transactionScript(tx, []string{target.slot + ":"}, true, in.KeepSettings)
	handedOff = true
	moved, err := r.run("/bin/sh -s", script, 2048)
	if err != nil {
		result := fail(err)
		var exit *ssh.ExitError
		if !errors.As(err, &exit) || exit.Signal() != "" || strings.Contains(err.Error(), "Could not release the install lock") {
			result.State = "unconfirmed"
		}
		return result
	}
	progress(90, "Checking the backup and active menu folder")
	live := root + "/Plugins/" + target.slot
	old := tx + "/old-" + target.slot
	verify := "test ! -e " + live + " && test ! -L " + live + " && test -d " + old + " && test -f " + old + "/" + target.slot + ".manifest"
	if _, err = r.run(verify, nil, 256); err != nil || strings.TrimSpace(string(moved)) != target.slot {
		result := fail(errors.New("Could not confirm removal. Inspect the head unit before retrying"))
		result.State = "unconfirmed"
		return result
	}
	message := "SupraLink removed. A Windows reinstall will use default settings."
	if in.KeepSettings {
		message = "SupraLink removed. The next Windows install will restore saved settings."
	}
	return outcome{State: "uninstalled", Message: message, BackupPath: tx}
}
