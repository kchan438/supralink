//go:build scanner

package main

import (
	"archive/zip"
	"bytes"
	"encoding/xml"
	"io"
	"os"
	"testing"
)

func TestCatalog(t *testing.T) {
	c := loadCatalog()
	if len(c.Fields) != 582 || len(c.Requests) != 578 || len(c.CAN) != 33 {
		t.Fatal("wrong coverage")
	}
	for _, f := range c.Fields {
		if f.Div == 0 || f.Width < 1 || f.Width > 4 {
			t.Fatal(f)
		}
	}
}

func TestDecode(t *testing.T) {
	c := loadCatalog()
	for _, tc := range []struct {
		req, raw string
		value    float64
		status   string
	}{
		{"224807", "6248070526", 659, "Decoded"},
		{"224807", "62480705", 0, "Unexpected length"},
		{"224807", "624807FFFF", 0, "Check sentinel"},
		{"224807", "6248050526", 0, "Wrong echo"},
		{"224807", "7F2231", 0, "NRC 31"},
		{"224807", "7F2278", 0, "Pending"},
		{"224807", "7F0131", 0, "Wrong echo"},
		{"010C", "410C0A3E", 655.5, "Decoded"},
		{"0105", "41055E", 54, "Decoded"},
		{"0155", "41558080", 0, "Decoded"},
		{"0156", "41564080", -50, "Decoded"},
		{"225624", "625624FF", -0.75, "Decoded"},
		{"2258ED", "6258EDFF", 0, "Check sentinel"},
		{"0167", "4167015000", 40, "Decoded"},
		{"225910", "62591000", 0, "Decoded"},
	} {
		f := c.first(tc.req)
		v, s := decode(f, tc.raw)
		if v != tc.value || s != tc.status {
			t.Errorf("%s %s: got %v %s", tc.req, tc.raw, v, s)
		}
	}
}

func TestSimulationWorkbook(t *testing.T) {
	dir := t.TempDir()
	path, err := survey(dir, "SIMULATED", demoRead)
	if err != nil {
		t.Fatal(err)
	}
	z, err := zip.OpenReader(path)
	if err != nil {
		t.Fatal(err)
	}
	defer z.Close()
	for _, f := range z.File {
		r, _ := f.Open()
		data, _ := io.ReadAll(r)
		r.Close()
		d := xml.NewDecoder(bytes.NewReader(data))
		for {
			_, e := d.Token()
			if e == io.EOF {
				break
			}
			if e != nil {
				t.Fatalf("%s: %v", f.Name, e)
			}
		}
		if f.Name == "xl/worksheets/sheet1.xml" && !bytes.Contains(data, []byte("SIMULATED")) {
			t.Fatal("missing provenance")
		}
	}
	entries, _ := os.ReadDir(dir)
	if len(entries) < 2 {
		t.Fatal("missing journal")
	}
}
