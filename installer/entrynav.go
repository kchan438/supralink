package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"runtime"
	"strings"
	"time"
)

// EntryNav2's framework-specific tar installations are implemented in the
// published Windows release. Use its local API only for that platform.
var entryEngineSHA = map[string]string{
	"amd64": "7b233e3ae599879f0ef76d19f1543b69c0e20f120ea1b79d136db4f7d6aaee46",
	"arm64": "b35c10598b8218f52fc3ef0f8cb238ee9624c1b57fc21c40c49d6aef18c65774",
}

var enginePath = regexp.MustCompile(`^/[0-9a-f]{48}/$`)

func entryPayload(in request) ([]byte, error) {
	if in.Fullscreen || in.CarPlay || in.WiFi || in.Uninstall || in.EntryPassword == "" {
		return nil, errors.New("Choose EntryNav2 menus and enter the existing SSH password for wired ENET.")
	}
	if _, err := usableIP(strings.TrimSpace(in.Head)); err != nil {
		return nil, err
	}
	if _, err := choose(in.Apps); err != nil {
		return nil, err
	}
	for _, name := range in.Apps {
		if name == "HudTest" {
			return nil, errors.New("HUD Gauges requires NBT Evo.")
		}
	}
	return json.Marshal(map[string]any{
		"EntryNav": true, "Apps": in.Apps, "Head": strings.TrimSpace(in.Head),
		"EntryPassword": in.EntryPassword, "Fingerprint": in.Fingerprint,
		"DisplayResolution": "1280x480", "CheckOnly": in.CheckOnly,
	})
}

func performEntryNav(in request) outcome {
	fail := func(err error) outcome { return outcome{Message: err.Error()} }
	data, err := entryPayload(in)
	if err != nil {
		return fail(err)
	}
	exe, err := os.Executable()
	if err != nil {
		return fail(err)
	}
	engine := filepath.Join(filepath.Dir(exe), "engine", "ID6AppsInstaller.exe")
	binary, err := os.ReadFile(engine)
	if err != nil || digest(binary) != entryEngineSHA[runtime.GOARCH] {
		return fail(errors.New("Extract the complete SupraLink ZIP. The matching v0.7.18 EntryNav2 installer is missing or has a different checksum."))
	}
	result, err := entryOperation(engine, data)
	if err != nil {
		return fail(err)
	}
	return result
}

func entryOperation(engine string, data []byte) (outcome, error) {
	ctx, cancel := context.WithTimeout(context.Background(), 4*time.Minute)
	defer cancel()
	cmd := exec.CommandContext(ctx, engine, "-no-browser")
	out, err := cmd.StdoutPipe()
	if err != nil {
		return outcome{}, err
	}
	if err := cmd.Start(); err != nil {
		return outcome{}, err
	}
	defer func() { cancel(); _ = cmd.Wait() }()
	line, err := bufio.NewReader(io.LimitReader(out, 512)).ReadString('\n')
	if err != nil {
		return outcome{}, errors.New("The EntryNav2 installer could not start its local service.")
	}
	u, err := url.Parse(strings.TrimSpace(line))
	if err != nil || u.Scheme != "http" || u.Hostname() != "127.0.0.1" || u.Port() == "" ||
		u.User != nil || !enginePath.MatchString(u.Path) || u.RawQuery != "" || u.Fragment != "" {
		return outcome{}, errors.New("Unexpected EntryNav2 installer address.")
	}
	req, err := http.NewRequestWithContext(ctx, http.MethodPost, u.String()+"install", bytes.NewReader(data))
	if err != nil {
		return outcome{}, err
	}
	req.Header.Set("Origin", "http://"+u.Host)
	req.Header.Set("Content-Type", "application/json")
	client := http.Client{CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}
	resp, err := client.Do(req)
	if err != nil {
		return outcome{}, fmt.Errorf("EntryNav2 installer connection: %w", err)
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		return outcome{}, fmt.Errorf("EntryNav2 installer returned HTTP %d.", resp.StatusCode)
	}
	var result outcome
	err = json.NewDecoder(io.LimitReader(resp.Body, 65536)).Decode(&result)
	return result, err
}
