package main

import (
	"bytes"
	"crypto/sha256"
	_ "embed"
	"encoding/xml"
	"errors"
	"fmt"
	"io"
	"path"
	"strings"
)

const receiptName = "supralink-install.sha256"

var legacyFiles = []string{"BoostDeck.manifest", "BoostDeck.xml", "BoostDeck_ALL_Images.zip", "boostdeck-collector-qnx", "libBoostDeck.so"}

// SHA-256 over the concatenated binary SHA-256 digests in legacyFiles order.
// Only complete sets from distributed packages or the previous checked-in bundle qualify.
var legacyBuilds = map[string]string{
	"f51b0f4e755dcf9c8587b630eeab02b187a04deb30183b5e63e8a949bce1c849": "beta.1",
	"b25a64ed4269769af3ce54badeb341617fbeb84c0c72dd43a72e8987858e6b52": "beta.2",
	"349fcc11ff6ca2f1a911147f4db26257dcd416c02b8a734d6190094d45bcf964": "beta.3 and beta.4",
	"14cb16379d9788dd137edf3a137fdd87506e0017739efd3358ac62894a38ed64": "beta.5 candidate",
	"729cb5abb4365a3f2f296fb00d8e83e1cd924612717615b69930b5237ede3610": "bundled at dd859b3",
}

func payloadFingerprint(names []string, files map[string][]byte) string {
	var hashes []byte
	for _, name := range names {
		sum := sha256.Sum256(files[name])
		hashes = append(hashes, sum[:]...)
	}
	return digest(hashes)
}

func dashboardReceipt(files map[string][]byte) []byte {
	return []byte("SupraLink/1 " + payloadFingerprint(dashboardFiles, files) + "\n")
}

type dashboardTransaction struct {
	r  remoteRunner
	tx string
}

//go:embed standalone-transaction.sh
var transactionShell string

func independentManifest(data []byte) bool {
	const config = "/plugin/config"
	const connector = config + "/dependencies/pluginAppConnector"
	const params = config + "/parameters"
	// Empty values are containers. Each listed element must occur exactly once.
	required := map[string]string{
		"/plugin": "", "/plugin/name": supraLink.name, "/plugin/type": "App", "/plugin/file": "{pluginDir}/SupraLink",
		config: "", config + "/autoStart": "yes", config + "/dependencies": "", connector: "",
		connector + "/type": "Etch", connector + "/id": supraLink.connector, connector + "/asyncCallbacks": "yes",
		params: "", params + "/DescFile": "{pluginDir}/SupraLink.xml", params + "/ImageDBFile": "{pluginDir}/SupraLink_ALL_Images.zip",
	}
	seen := make(map[string]bool, len(required))
	dec := xml.NewDecoder(bytes.NewReader(bytes.TrimPrefix(data, []byte("\uFEFF"))))
	parent := ""
	for {
		token, err := dec.Token()
		if err != nil {
			return err == io.EOF && len(seen) == len(required)
		}
		switch element := token.(type) {
		case xml.StartElement:
			name := parent + "/" + element.Name.Local
			value, known := required[name]
			if !known || element.Name.Space != "" {
				if parent == "" || dec.Skip() != nil {
					return false
				}
				continue
			}
			if seen[name] {
				return false
			}
			seen[name] = true
			if value == "" {
				parent = name
				continue
			}
			var field struct {
				Text  string    `xml:",chardata"`
				Child *struct{} `xml:",any"`
			}
			if dec.DecodeElement(&field, &element) != nil || field.Child != nil || strings.TrimSpace(field.Text) != value {
				return false
			}
		case xml.EndElement:
			parent = parent[:strings.LastIndexByte(parent, '/')]
		case xml.CharData:
			if parent == "" && len(bytes.TrimSpace(element)) != 0 {
				return false
			}
		}
	}
}

func (d dashboardTransaction) script(body string) ([]byte, error) {
	return d.runScript("/bin/sh -s", body)
}

func (d dashboardTransaction) runScript(command, body string) ([]byte, error) {
	header := fmt.Sprintf("set -eu\ntx=%s\nplugins=%s/Plugins\nlock=%s\nops=%s/%s\njournalops=%s/%s\n",
		d.tx, root, installLock, d.tx, fileOpsName, d.tx, journalOpsName)
	return d.r.run(command, []byte(header+mutableDashboardFiles+body), 4096)
}

// Discovery and locked publication must agree on the files an installed app may write.
const mutableDashboardFiles = `mutable_dashboard_file() {
    case "$2" in
        gateway-ip.txt|supralink.prefs|tire-profile) return 0 ;;
        supralink.prefs.tmp|tire-profile.??????) test "$1" = SupraLink ;;
        *) return 1 ;;
    esac
}
`

// Inspect direct children, including dotfiles, without following links. Only
// the fixed names below are ever used in a remote read command.
func (d dashboardTransaction) ownership(app string) (string, error) {
	names := legacyFiles
	extras := ""
	if app == "SupraLink" {
		names = dashboardFiles
		extras = "|" + receiptName
	}
	body := `dir="$plugins/` + app + `"
if test -L "$dir"; then echo unknown; exit; fi
if test ! -e "$dir"; then echo absent; exit; fi
if ! test -d "$dir"; then echo unknown; exit; fi
test -r "$dir" && test -x "$dir" || exit 1
for file in "$dir"/* "$dir"/.[!.]* "$dir"/..?*; do
    if test -L "$file"; then echo unknown; exit; fi
    test -e "$file" || continue
    if ! test -f "$file"; then echo unknown; exit; fi
    test -r "$file" || exit 1
    case "${file##*/}" in
        ` + strings.Join(names, "|") + extras + `) ;;
        *) mutable_dashboard_file "${dir##*/}" "${file##*/}" || { echo unknown; exit; } ;;
    esac
done
for name in ` + strings.Join(names, " ") + `; do
    if ! test -f "$dir/$name"; then echo unknown; exit; fi
done
if test "${dir##*/}" = SupraLink && test ! -f "$dir/supralink-install.sha256"; then echo unknown; exit; fi
echo candidate
`
	out, err := d.script(body)
	if err != nil {
		return "", err
	}
	switch state := strings.TrimSpace(string(out)); state {
	case "absent", "unknown":
		return state, nil
	case "candidate":
	default:
		return "", errors.New("unexpected dashboard inventory")
	}
	files := make(map[string][]byte)
	dir := root + "/Plugins/" + app + "/"
	for _, name := range names {
		file := dir + name
		data, err := d.r.run("test ! -L "+file+" && test -f "+file+" && cat "+file, nil, 32<<20)
		if err != nil {
			return "", fmt.Errorf("could not identify %s: %w", name, err)
		}
		files[name] = data
	}
	if app == "BoostDeck" {
		if _, ok := legacyBuilds[payloadFingerprint(names, files)]; ok {
			return d.saveReference(app, files)
		}
	} else {

		receipt, err := d.r.run("cat "+dir+receiptName, nil, 256)
		if err != nil {
			return "", fmt.Errorf("could not read installation receipt: %w", err)
		}
		if bytes.Equal(receipt, dashboardReceipt(files)) && independentManifest(files["SupraLink.manifest"]) {
			files[receiptName] = receipt
			return d.saveReference(app, files)
		}
	}
	return "unknown", nil
}

// Keep a target-side copy of the bytes verified by the desktop. Publication
// compares them under the lock. This also detects a concurrent firmware or
// third-party change between discovery and publication.
func (d dashboardTransaction) reference(label, source string, files map[string][]byte) error {
	dir := d.tx + "/ref-" + label
	if _, err := d.r.run("mkdir "+dir, nil, 256); err != nil {
		return err
	}
	for name, want := range files {
		src, dst := source+"/"+name, dir+"/"+name
		actual, err := d.r.run("test ! -L "+src+" && test -f "+src+" && cat "+src+" > "+dst+" && cat "+dst, nil, len(want)+1)
		if err != nil || !bytes.Equal(actual, want) {
			return fmt.Errorf("%s changed during preparation", name)
		}
	}
	return nil
}

func (d dashboardTransaction) saveReference(app string, files map[string][]byte) (string, error) {
	if err := d.reference(app, root+"/Plugins/"+app, files); err != nil {
		return "", err
	}
	return "owned", nil
}

func (d dashboardTransaction) transaction(mode string) ([]byte, error) {
	command := d.tx + "/" + journalOpsName + " guard " + root + "/GaugeDeck-publisher-guard /bin/sh -s"
	return d.runScript(command, "mode="+mode+"\n"+transactionShell)
}

func (d dashboardTransaction) prepare() error {
	current, err := d.ownership("SupraLink")
	if err != nil {
		return err
	}
	if current == "unknown" {
		return errors.New("existing SupraLink directory has unknown or modified files; installation stopped")
	}
	if _, err = d.ownership("BoostDeck"); err != nil {
		return err
	}
	registry, err := checkedManifests(d.r, supraLink)
	if err != nil {
		return err
	}
	for file, data := range registry {
		reference := d.tx + "/ref-registry/" + strings.TrimPrefix(file, root+"/Plugins/")
		if _, err := d.r.run("umask 077; mkdir -p "+path.Dir(reference)+" && set -C && cat > "+reference, data, 512); err != nil {
			return fmt.Errorf("could not save plugin registration: %w", err)
		}
	}
	return nil
}

func (d dashboardTransaction) verifyStaging(expected map[string][]byte) error {
	files := make(map[string][]byte, len(expected))
	for file, want := range expected {
		files[path.Base(file)] = want
	}
	return d.reference("new", d.tx+"/new-SupraLink", files)
}
