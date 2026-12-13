//go:build scanner

package main

import (
	"bytes"
	"encoding/hex"
	"io"
	"net"
	"os"
	"strings"
	"testing"
)

func TestMostFrames(t *testing.T) {
	var out bytes.Buffer
	data, _ := hex.DecodeString("00000400000029410C0A3E02000000000014")
	r := bytes.NewReader(data)
	got, e := mostRead(&out, r, "010C")
	if e != nil || got.Raw != "410C0A3E" || got.MS != 41 || out.String() != "\x01\x00\x0c" {
		t.Fatal(got, e)
	}
	got, e = mostRead(&out, r, "224807")
	if e != nil || got.Issue != "Route refused" {
		t.Fatal(got, e)
	}
	if _, e = mostRead(&out, r, "224807"); e == nil {
		t.Fatal("EOF")
	}
}
func TestHSFZ(t *testing.T) {
	c, s := net.Pipe()
	defer c.Close()
	go func() {
		defer s.Close()
		b := make([]byte, 11)
		if _, err := io.ReadFull(s, b); err != nil || hex.EncodeToString(b) != "000000050001f412224807" {
			return
		}
		for _, p := range []string{"00000002000212f4", "00000005000112f47f2278", "00000007000129f4624807ffff", "00000007000112f46248070526"} {
			b, _ := hex.DecodeString(p)
			s.Write(b[:2])
			s.Write(b[2:])
		}
	}()
	got, e := hsfzRead(c, "224807")
	if e != nil || got.Raw != "6248070526" {
		t.Fatal(got, e)
	}
}
func TestInterruptedRPM(t *testing.T) {
	n := 0
	path, e := survey(t.TempDir(), "MOST", func(q string) (sample, error) { n++; return sample{}, io.EOF })
	if e == nil || n != 1 || !strings.HasSuffix(path, "-partial.xlsx") {
		t.Fatal(path, n, e)
	}
	if _, e = os.Stat(path); e != nil {
		t.Fatal(e)
	}
}
func TestNoPublicTargets(t *testing.T) {
	for _, ip := range []string{"127.0.0.1", "8.8.8.8", "example.org", "169.254.255.255", "::1", "10.1.2.3;id"} {
		if allowedIP(ip) {
			t.Fatal(ip)
		}
	}
	if !allowedIP("169.254.199.119") {
		t.Fatal("valid link-local IP")
	}
}
