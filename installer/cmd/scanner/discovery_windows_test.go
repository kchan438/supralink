//go:build scanner

package main

import (
	"bytes"
	"encoding/binary"
	"net"
	"strings"
	"testing"
	"time"
)

func identity(tag string) []byte {
	body := []byte("DIAGADR" + tag + "BMWMAC001122334455")
	b := make([]byte, 6)
	binary.BigEndian.PutUint32(b, uint32(len(body)))
	b[5] = 0x11
	return append(b, body...)
}

func TestGatewayIdentity(t *testing.T) {
	ok := identity("10")
	wrongKind := identity("10")
	wrongKind[5] = 1
	for _, b := range [][]byte{nil, ok[:5], ok[:len(ok)-1], identity("63"), identity("62"), wrongKind, identity("100")} {
		if isGateway(b) {
			t.Fatalf("invalid gateway accepted %x", b)
		}
	}
	if !isGateway(ok) {
		t.Fatal("gateway ignored")
	}
}

func TestGatewayChoice(t *testing.T) {
	local := "169.254.20.2"
	found := "169.254.20.3"
	for _, test := range []struct {
		hosts       []string
		value, want string
	}{
		{[]string{found}, "", found},
		{nil, "", ""},
		{nil, found, found},
		{[]string{found, "169.254.20.4"}, "", ""},
		{[]string{found}, "169.254.20.4", "169.254.20.4"},
		{nil, local, ""},
		{nil, "8.8.8.8", ""},
	} {
		got, e := chooseGateway(local, test.hosts, func(prompt string) string {
			if strings.Contains(prompt, "169.254.21.3") {
				t.Fatal("stale default")
			}
			return test.value
		})
		if got != test.want || (e != nil) != (test.want == "") {
			t.Fatal(test, got, e)
		}
	}
}

func TestDiscoveryOnLoopback(t *testing.T) {
	srv, e := net.ListenUDP("udp4", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
	if e != nil {
		t.Fatal(e)
	}
	defer srv.Close()
	srv.SetDeadline(time.Now().Add(2 * time.Second))
	done := make(chan bool, 1)
	go func() {
		b := make([]byte, 64)
		n, peer, e := srv.ReadFromUDP(b)
		if e != nil || !bytes.Equal(b[:n], []byte{0, 0, 0, 0, 0, 17}) || peer.IP.String() != "127.0.0.1" {
			done <- false
			return
		}
		for _, id := range []string{"63", "10", "10"} {
			if _, e = srv.WriteToUDP(identity(id), peer); e != nil {
				done <- false
				return
			}
		}
		done <- true
	}()
	ips, e := identify("127.0.0.1", srv.LocalAddr().(*net.UDPAddr), 300*time.Millisecond)
	if !<-done || e != nil || len(ips) != 1 || ips[0] != "127.0.0.1" {
		t.Fatal(ips, e)
	}
}
