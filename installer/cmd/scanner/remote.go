//go:build scanner

package main

import (
	"bytes"
	"crypto/rand"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"net"
	"os"
	"regexp"
	"strings"
	"time"

	"golang.org/x/crypto/ssh"
)

type head struct {
	*ssh.Client
	conn  net.Conn
	split bool
}

func (h *head) route(command string) string {
	if h.split {
		return "on -f hu-omap /bin/sh -c '" + strings.ReplaceAll(command, "'", "'\\''") + "'"
	}
	return command
}
func (h *head) deadline() { h.conn.SetDeadline(time.Now().Add(18 * time.Second)) }

func (h *head) run(cmd string, data []byte) ([]byte, error) {
	h.deadline()
	s, e := h.NewSession()
	if e != nil {
		return nil, e
	}
	defer s.Close()
	s.Stdin = bytes.NewReader(data)
	s.Stderr = os.Stderr
	stdout, e := s.StdoutPipe()
	if e != nil {
		return nil, e
	}
	if e = s.Start(h.route(cmd)); e != nil {
		return nil, e
	}
	out, e := io.ReadAll(io.LimitReader(stdout, 1<<20))
	if e != nil {
		return nil, e
	}
	if len(out) >= 1<<20 {
		return nil, errors.New("SSH reply too large")
	}
	return out, s.Wait()
}

func (h *head) verify() error {
	info, e := h.run("uname -a", nil)
	if e != nil {
		return e
	}
	version := ""
	if strings.Contains(strings.ToLower(string(info)), "hu-jacinto") {
		v, _ := h.run("cat /etc/nbt_version.txt", nil)
		version = string(v)
		h.split = true
		info, e = h.run("uname -a", nil)
		if e != nil {
			return e
		}
	}
	fields := strings.Fields(string(info))
	if len(fields) < 4 || fields[0] != "QNX" || fields[2] != "6.5.0" || fields[len(fields)-1] != "armle" {
		return errors.New("expected the QNX 6.5.0 ARM head unit")
	}
	pattern := regexp.MustCompile(`(?i)\bNBTevo[_ \t]+([a-z][0-9]{5}[a-z])\b`)
	if !pattern.MatchString(version) {
		v, _ := h.run("cat /opt/sys/etc/nbt_version.txt", nil)
		version = string(v)
	}
	match := pattern.FindStringSubmatch(version)
	if len(match) != 2 || !strings.EqualFold(match[1], "T24081I") {
		return errors.New("could not confirm NBTevo_T24081I. No helper uploaded")
	}
	return nil
}

func (h *head) scan(dir string) (path string, err error) {
	if e := h.verify(); e != nil {
		return "", e
	}
	payload, e := assets.ReadFile("data/most.qnx")
	if e != nil || len(payload) < 52 || string(payload[:4]) != "\x7fELF" || payload[18] != 40 {
		return "", errors.New("missing ARM helper. Build with tools/build-scanner.ps1")
	}
	var randID [12]byte
	if _, e = rand.Read(randID[:]); e != nil {
		return "", e
	}
	// The T24081I shell has rm but no rmdir command. Create one random,
	// owner-only file without clobbering an existing path.
	file := "/var/opt/hmi/data/ID5/.sl-scan-" + hex.EncodeToString(randID[:])
	cleanup := "rm -f " + file
	// Keep a hangup/interrupt handler during both transfer steps, before
	// the long-running reader shell installs its normal exit trap.
	guard := "trap '" + cleanup + "; exit 1' 1 2 15; "
	if _, e = h.run("umask 077; set -C; test ! -e "+file+" && test ! -L "+file+" || exit 1; "+guard+"cat > "+file+" || { "+cleanup+"; exit 1; }", payload); e != nil {
		return "", fmt.Errorf("could not complete temporary upload at %s: %w", file, e)
	}
	defer func() {
		if _, e := h.run(cleanup+" && test ! -e "+file+" && test ! -L "+file, nil); e != nil {
			err = errors.Join(err, fmt.Errorf("could not verify cleanup of %s: %w", file, e))
		}
	}()
	check, e := h.run(guard+"cat "+file, nil)
	if e != nil || !bytes.Equal(check, payload) {
		return "", errors.New("uploaded reader did not verify")
	}
	h.deadline()
	s, e := h.NewSession()
	if e != nil {
		return "", e
	}
	defer s.Close()
	s.Stderr = os.Stderr
	w, e := s.StdinPipe()
	if e != nil {
		return "", e
	}
	r, e := s.StdoutPipe()
	if e != nil {
		return "", e
	}
	cmd := "trap 'exit 1' 1 2 15; trap '" + cleanup + "' 0; chmod 700 " + file + " && LD_LIBRARY_PATH=/opt/sys/lib:/lib:/usr/lib " + file
	if e = s.Start(h.route(cmd)); e != nil {
		return "", e
	}
	path, err = survey(dir, "MOST", func(q string) (sample, error) { h.deadline(); return mostRead(w, r, q) })
	h.deadline()
	w.Close()
	return path, errors.Join(err, s.Wait())
}
