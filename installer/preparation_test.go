package main

import (
	"bytes"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

type interceptInstall struct {
	shellFixture
	before func(string, []byte) error
}

func (f interceptInstall) run(cmd string, input []byte, limit int) ([]byte, error) {
	if err := f.before(cmd, input); err != nil {
		return nil, err
	}
	return f.shellFixture.run(cmd, input, limit)
}

func TestConnectorChangeBeforePublication(t *testing.T) {
	for _, state := range []string{"new", "changed"} {
		t.Run(state, func(t *testing.T) {
			dir := shellFixtureDir(t)
			other := filepath.Join(dir, "Plugins", "Other", "Other.manifest")
			write := func(id int) {
				if err := os.MkdirAll(filepath.Dir(other), 0755); err != nil {
					t.Fatal(err)
				}
				data := fmt.Sprintf("<plugin><name>Other</name><config><dependencies><pluginAppConnector><id>%d</id></pluginAppConnector></dependencies></config></plugin>", id)
				if err := os.WriteFile(other, []byte(data), 0644); err != nil {
					t.Fatal(err)
				}
			}
			if state == "changed" {
				write(123)
			}
			raced := false
			fixture := interceptInstall{shellFixture{dir: dir}, func(cmd string, data []byte) error {
				if bytes.Contains(data, []byte("mode=publish\n")) {
					write(243)
					raced = true
				}
				return nil
			}}
			_, err := install(fixture, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink)
			if !raced || err == nil || !strings.Contains(err.Error(), "registrations changed") {
				t.Fatalf("connector claim during publication: injected=%v, err=%v", raced, err)
			}
			if _, err = os.Stat(filepath.Join(dir, "Plugins", "SupraLink")); !os.IsNotExist(err) {
				t.Fatalf("published conflicting app: %v", err)
			}
			dirs, err := filepath.Glob(filepath.Join(dir, "GaugeDeck-????????????????"))
			if err != nil || len(dirs) != 0 {
				t.Fatalf("late registration refusal left preparation directories: %v, %v", dirs, err)
			}
		})
	}
}

func TestPublicationDisconnectRetainsTransaction(t *testing.T) {
	dir := shellFixtureDir(t)
	disconnected := errors.New("connection lost")
	fixture := interceptInstall{shellFixture{dir: dir}, func(cmd string, input []byte) error {
		if bytes.Contains(input, []byte("mode=publish\n")) {
			return disconnected
		}
		return nil
	}}
	tx, err := install(fixture, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink)
	if tx == "" || !errors.Is(err, disconnected) {
		t.Fatalf("unconfirmed publication returned %q, %v", tx, err)
	}
	if _, err := os.Stat(filepath.Join(dir, filepath.Base(tx), "ref-new", "SupraLink.manifest")); err != nil {
		t.Fatal("lost recovery data on disconnect", err)
	}
}

func TestRefusedSlotDoesNotRetainStaging(t *testing.T) {
	dir := shellFixtureDir(t)
	slot := filepath.Join(dir, "Plugins", "SupraLink")
	if err := os.MkdirAll(slot, 0755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(slot, "SupraLink.manifest"), []byte("<plugin><name>SupraLink</name></plugin>"), 0644); err != nil {
		t.Fatal(err)
	}
	fixture := interceptInstall{shellFixture{dir: dir}, func(cmd string, data []byte) error {
		if len(data) > 0 && strings.Contains(cmd, "/new-SupraLink/") {
			t.Fatalf("uploaded dashboard before checking ownership: %s", cmd)
		}
		return nil
	}}
	for i := 0; i < 2; i++ {
		if _, err := install(fixture, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); err == nil || !strings.Contains(err.Error(), "unknown or modified") {
			t.Fatalf("unexpected result for occupied slot: %v", err)
		}
	}
	tx, err := filepath.Glob(filepath.Join(dir, "GaugeDeck-????????????????"))
	if err != nil || len(tx) != 0 {
		t.Fatalf("left transactions after refusing an unowned destination: %v, %v", tx, err)
	}
}

func TestTransientLegacyReadAbortsInstall(t *testing.T) {
	dir := shellFixtureDir(t)
	old := filepath.Join(dir, "Plugins", "BoostDeck")
	source, err := fs.Sub(archivedInstallerSource(), "payload/BoostDeck")
	if err != nil {
		t.Fatal(err)
	}
	if err = os.CopyFS(old, source); err != nil {
		t.Fatal(err)
	}
	before := directorySnapshot(t, old)
	transient := errors.New("interrupted read")
	fixture := interceptInstall{shellFixture{dir: dir}, func(cmd string, data []byte) error {
		if strings.Contains(cmd, "cat "+root+"/Plugins/BoostDeck/BoostDeck.xml") {
			return transient
		}
		return nil
	}}
	if _, err = install(fixture, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); !errors.Is(err, transient) {
		t.Fatalf("legacy identification read: %v", err)
	}
	if _, err = os.Stat(filepath.Join(dir, "Plugins", "SupraLink")); !os.IsNotExist(err) {
		t.Fatalf("unexpected independent slot: %v", err)
	}
	if directorySnapshot(t, old) != before {
		t.Fatal("changed legacy files")
	}
	if _, err = install(shellFixture{dir: dir}, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink); err != nil {
		t.Fatal("retry", err)
	}
}
