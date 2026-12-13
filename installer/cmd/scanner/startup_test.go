//go:build scanner

package main

import (
	"bytes"
	"errors"
	"io"
	"os"
	"strings"
	"testing"
)

func TestSleepingDME(t *testing.T) {
	var seen []string
	path, err := survey(t.TempDir(), "MOST", func(q string) (sample, error) {
		seen = append(seen, q)
		return sample{Issue: "Timeout", MS: 2000}, nil
	})
	if err == nil || strings.Contains(err.Error(), "Malformed") || !strings.Contains(err.Error(), "ignition") || !strings.Contains(err.Error(), "2000 ms") {
		t.Errorf("want clear timed-out ignition guidance, got %v", err)
	}
	if strings.Join(seen, ",") != "224807,224205,224300" || !strings.HasSuffix(path, "-partial.xlsx") {
		t.Fatalf("unexpected attempts: %v", seen)
	}
}

func TestFirstTimeoutThenValidBoost(t *testing.T) {
	var seen []string
	path, err := survey(t.TempDir(), "MOST", func(q string) (sample, error) {
		seen = append(seen, q)
		switch q {
		case "224807":
			return sample{Issue: "Timeout", MS: 2001}, nil
		case "224205":
			return sample{Raw: "62420531FB", MS: 313}, nil
		case "224300":
			return sample{Raw: "6243000E24", MS: 254}, nil
		default:
			return sample{}, io.EOF
		}
	})
	if !errors.Is(err, io.EOF) || strings.Join(seen, ",") != "224807,224205,224300,224201" {
		t.Fatal(seen, err)
	}
	b, e := os.ReadFile(strings.TrimSuffix(path, "-partial.xlsx") + ".jsonl")
	if e != nil || bytes.Count(b, []byte("224807")) != 1 || !bytes.Contains(b, []byte("Timeout")) || !bytes.Contains(b, []byte("62420531FB")) {
		t.Fatal(string(b), e)
	}
}

func TestRefusalIsNotSleep(t *testing.T) {
	n := 0
	_, err := survey(t.TempDir(), "MOST", func(q string) (sample, error) {
		n++
		return sample{Issue: "Route refused", MS: 12}, nil
	})
	if err == nil || n != 1 || !strings.Contains(err.Error(), "Route refused") || strings.Contains(err.Error(), "Malformed") {
		t.Fatalf("%d: %v", n, err)
	}
}
