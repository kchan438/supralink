//go:build scanner

package main

import (
	"archive/zip"
	"bufio"
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"encoding/xml"
	"errors"
	"fmt"
	"net"
	"os"
	"strings"
	"testing"
	"time"

	"golang.org/x/crypto/ssh"
)

func TestSessionHostKey(t *testing.T) {
	key := func() ssh.PublicKey {
		pub, _, err := ed25519.GenerateKey(rand.Reader)
		if err != nil {
			t.Fatal(err)
		}
		k, err := ssh.NewPublicKey(pub)
		if err != nil {
			t.Fatal(err)
		}
		return k
	}
	saved := input
	defer func() { input = saved }()
	input = bufio.NewReader(strings.NewReader("YES\nNO\n"))
	left, right := net.Pipe()
	defer left.Close()
	defer right.Close()
	verified := false
	check := headKeyCallback(left, "test", &verified)
	first := key()
	again, err := ssh.ParsePublicKey(first.Marshal())
	if err != nil {
		t.Fatal(err)
	}
	if err = check("", nil, first); err != nil || !verified {
		t.Fatal("initial verification", err)
	}
	if err = check("", nil, again); err != nil {
		t.Error("same key rejected on rekey", err)
	}
	if check("", nil, key()) == nil {
		t.Error("changed key accepted")
	}
	verified = false
	if headKeyCallback(left, "test", &verified)("", nil, first) == nil || verified {
		t.Error("unconfirmed key accepted")
	}
}

func sheetValues(t *testing.T, path string, sheet int) map[string][]string {
	t.Helper()
	z, err := zip.OpenReader(path)
	if err != nil {
		t.Fatal(err)
	}
	defer z.Close()
	f, err := z.Open(fmt.Sprintf("xl/worksheets/sheet%d.xml", sheet))
	if err != nil {
		t.Fatal(err)
	}
	defer f.Close()
	var doc struct {
		Rows []struct {
			Cells []struct {
				Text   string `xml:"is>t"`
				Number string `xml:"v"`
			} `xml:"c"`
		} `xml:"sheetData>row"`
	}
	if err := xml.NewDecoder(f).Decode(&doc); err != nil {
		t.Fatal(err)
	}
	out := map[string][]string{}
	for _, row := range doc.Rows {
		var values []string
		for _, cell := range row.Cells {
			values = append(values, cell.Text+cell.Number)
		}
		if sheet == 5 {
			out[values[3]] = values
		} else {
			out[values[0]] = values
		}
	}
	return out
}

func TestMixedMeasurementReport(t *testing.T) {
	samples := map[string]sample{
		"0115":   {Raw: "41159FFF"},
		"0167":   {Raw: "416702008E"},
		"0168":   {Raw: "4168075A5E49000000"},
		"2258EA": {Raw: "7F2231"},
	}
	path := t.TempDir() + "/mixed.xlsx"
	if err := export(path, "MOST", time.Now(), loadCatalog(), samples, nil); err != nil {
		t.Fatal(err)
	}
	summary := sheetValues(t, path, 1)
	for name, want := range map[string]string{
		"Positive replies (requests)": "3", "Decoded measurements": "2", "Check sentinel (measurements)": "1",
		"Sensor absent (measurements)": "1", "Unexpected length (measurements)": "2", "Negative reply (requests)": "1",
	} {
		if row := summary[name]; len(row) != 2 || row[1] != want {
			t.Errorf("%s got %v, want %s", name, row, want)
		}
	}
	raw := sheetValues(t, path, 5)
	for req, want := range map[string]string{"0115": "Positive / Check sentinel", "0167": "Positive / Sensor absent", "0168": "Positive / Unexpected length", "2258EA": "NRC 31"} {
		if row := raw[req]; len(row) < 6 || row[5] != want {
			t.Errorf("%s got %v, want %s", req, row, want)
		}
	}
}

// Return a valid RPM frame, then time out reading the next reply.
type timeoutConn struct {
	net.Conn
	reply *bytes.Reader
}

func (c timeoutConn) SetDeadline(time.Time) error { return nil }
func (c timeoutConn) Write(b []byte) (int, error) { return len(b), nil }
func (c timeoutConn) Close() error                { return nil }
func (c timeoutConn) Read(b []byte) (int, error) {
	if c.reply.Len() == 0 {
		return 0, os.ErrDeadlineExceeded
	}
	return c.reply.Read(b)
}

func TestReconnectFailureLeavesNextRequestUnqueried(t *testing.T) {
	attempts := 0
	failure := errors.New("connect failed")
	path, err := hsfzSurvey(t.TempDir(), func() (net.Conn, error) {
		attempts++
		if attempts > 1 {
			return nil, failure
		}
		return timeoutConn{reply: bytes.NewReader([]byte{0, 0, 0, 7, 0, 1, 0x12, 0xf4, 0x62, 0x48, 7, 5, 0x1d})}, nil
	})
	if !errors.Is(err, failure) || attempts != 2 || !strings.HasSuffix(path, "-partial.xlsx") {
		t.Fatal(path, err)
	}
	summary := sheetValues(t, path, 1)
	if summary["Attempted requests"][1] != "2" || summary["Unqueried requests"][1] != "576" {
		t.Error("wrong attempted count", summary["Attempted requests"])
	}
	if row := sheetValues(t, path, 3)["224205"]; row[2] != "Not queried" {
		t.Error("unsent request logged", row)
	}
	journal, err := os.ReadFile(strings.TrimSuffix(path, "-partial.xlsx") + ".jsonl")
	if err != nil || bytes.Count(journal, []byte{10}) != 2 || bytes.Contains(journal, []byte("224205")) || !bytes.Contains(journal, []byte("Timeout")) {
		t.Errorf("unexpected journal %s %v", journal, err)
	}
}

func TestSuspectWords(t *testing.T) {
	c := loadCatalog()
	for _, req := range []string{"224ACC", "224ACD", "2255A5"} {
		if _, s := decode(c.first(req), "62"+req[2:]+"7FFF"); s != "Check sentinel" {
			t.Errorf("%s returned %s", req, s)
		}
		if _, s := decode(c.first(req), "62"+req[2:]+"0100"); s != "Decoded" {
			t.Errorf("%s normal sample blocked", req)
		}
	}
	if v, s := decode(c.first("225572"), "6255727FFF"); s != "Decoded" || v != 0 {
		t.Errorf("centered zero got %g %s", v, s)
	}
}
