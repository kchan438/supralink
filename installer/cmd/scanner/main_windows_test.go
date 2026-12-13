//go:build scanner

package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestOfflineLauncher(t *testing.T) {
	d := t.TempDir()
	if e := launch("demo", d); e != nil {
		t.Fatal(e)
	}
	files, _ := filepath.Glob(filepath.Join(d, "SupraLink-SIMULATED-*.xlsx"))
	if len(files) != 1 {
		t.Fatal(files)
	}
	b, e := os.ReadFile(files[0])
	if e != nil || string(b[:2]) != "PK" {
		t.Fatal("no zip")
	}
	if e := launch("invalid", d); e == nil {
		t.Fatal("unknown mode")
	}
}
func TestEmbeddedHelper(t *testing.T) {
	b, e := assets.ReadFile("data/most.qnx")
	if e != nil || len(b) < 1000 || b[18] != 40 || b[4] != 1 {
		t.Fatal("missing 32-bit ARM reader")
	}
}
