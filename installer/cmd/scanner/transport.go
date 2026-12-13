//go:build scanner

package main

import (
	"bytes"
	"encoding/binary"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"net"
	"net/netip"
	"time"
)

func allowedIP(s string) bool {
	ip, e := netip.ParseAddr(s)
	if e != nil || !ip.Is4() || !(ip.IsLinkLocalUnicast() || ip.IsPrivate()) {
		return false
	}
	a := ip.As4()
	return a[3] != 255 && a[3] != 0
}

func dial(local, host, port string) (net.Conn, error) {
	if !allowedIP(local) || !allowedIP(host) || host == local {
		return nil, errors.New("select separate private or link-local IPv4 addresses")
	}
	d := net.Dialer{Timeout: 4 * time.Second, LocalAddr: &net.TCPAddr{IP: net.ParseIP(local)}}
	return d.Dial("tcp4", net.JoinHostPort(host, port))
}

func mostRead(w io.Writer, r io.Reader, q string) (sample, error) {
	key, _ := hex.DecodeString(q)
	if len(key) == 2 {
		key = []byte{1, 0, key[1]}
	}
	if _, e := w.Write(key); e != nil {
		return sample{}, e
	}
	var h [7]byte
	if _, e := io.ReadFull(r, h[:]); e != nil {
		return sample{}, fmt.Errorf("MOST helper ended before reply: %w", e)
	}
	n := binary.BigEndian.Uint16(h[1:])
	s := sample{MS: int64(binary.BigEndian.Uint32(h[3:]))}
	if n > 512 || h[0] > 3 || (h[0] != 0 && n != 0) {
		return s, errors.New("invalid MOST frame")
	}
	switch h[0] {
	case 1:
		s.Issue = "Timeout"
	case 2:
		s.Issue = "Route refused"
	case 3:
		return s, errors.New("MOST link lost")
	default:
		b := make([]byte, n)
		if _, e := io.ReadFull(r, b); e != nil {
			return s, e
		}
		s.Raw = fmt.Sprintf("%X", b)
	}
	return s, nil
}

func hsfzRead(c net.Conn, q string) (s sample, err error) {
	req, _ := hex.DecodeString(q)
	start := time.Now()
	defer func() { s.MS = time.Since(start).Milliseconds() }()
	if err = c.SetDeadline(start.Add(2500 * time.Millisecond)); err != nil {
		return
	}
	if _, err = c.Write(append([]byte{0, 0, 0, byte(len(req) + 2), 0, 1, 0xf4, 0x12}, req...)); err != nil {
		return
	}
	for i := 0; i < 40; i++ {
		var h [6]byte
		if _, err = io.ReadFull(c, h[:]); err != nil {
			return
		}
		n := binary.BigEndian.Uint32(h[:4])
		if n > 4096 {
			return s, errors.New("invalid HSFZ length")
		}
		b := make([]byte, n)
		if _, err = io.ReadFull(c, b); err != nil {
			return
		}
		switch binary.BigEndian.Uint16(h[4:]) {
		case 0x12:
			if _, err = c.Write([]byte{0, 0, 0, 2, 0, 0x13, 0, 0xf4}); err != nil {
				return
			}
		case 1:
			if len(b) < 3 || b[0] != 0x12 || b[1] != 0xf4 {
				continue
			}
			p := b[2:]
			if len(p) == 3 && p[0] == 0x7f && p[1] == req[0] {
				if p[2] == 0x78 {
					continue
				}
			} else if p[0] != req[0]+0x40 || !bytes.HasPrefix(p[1:], req[1:]) {
				continue
			}
			s.Raw = fmt.Sprintf("%X", p)
			return
		}
	}
	return s, errors.New("no matching DME reply")
}
