//go:build scanner

package main

import (
	"bytes"
	"encoding/binary"
	"errors"
	"fmt"
	"net"
	"net/netip"
	"slices"
	"strings"
	"time"

	"golang.org/x/sys/windows"
)

// The gateway advertises address 10. Ignore the head-unit replies (62/63).
// Parse only the identity envelope and never persist VIN or MAC fields.
func isGateway(b []byte) bool {
	if len(b) < 6 || binary.BigEndian.Uint32(b[:4]) != uint32(len(b)-6) || binary.BigEndian.Uint16(b[4:6]) != 0x11 {
		return false
	}
	return bytes.HasPrefix(b[6:], []byte("DIAGADR10BMW"))
}

func identify(local string, dst *net.UDPAddr, wait time.Duration) ([]string, error) {
	ip := net.ParseIP(local).To4()
	if ip == nil {
		return nil, errors.New("invalid ENET adapter")
	}
	conn, err := net.ListenUDP("udp4", &net.UDPAddr{IP: ip})
	if err != nil {
		return nil, err
	}
	defer conn.Close()
	raw, err := conn.SyscallConn()
	if err != nil {
		return nil, err
	}
	var opt error
	if err = raw.Control(func(fd uintptr) {
		opt = windows.SetsockoptInt(windows.Handle(fd), windows.SOL_SOCKET, windows.SO_BROADCAST, 1)
	}); err != nil {
		return nil, err
	}
	if opt != nil {
		return nil, opt
	}
	if err = conn.SetDeadline(time.Now().Add(wait)); err != nil {
		return nil, err
	}
	if _, err = conn.WriteToUDP([]byte{0, 0, 0, 0, 0, 0x11}, dst); err != nil {
		return nil, err
	}
	var found []string
	buf := make([]byte, 4096)
	for {
		n, peer, err := conn.ReadFromUDP(buf)
		if err != nil {
			var ne net.Error
			if errors.As(err, &ne) && ne.Timeout() {
				break
			}
			return nil, err
		}
		if !isGateway(buf[:n]) {
			continue
		}
		host := peer.IP.String()
		if !slices.Contains(found, host) {
			found = append(found, host)
		}
	}
	slices.Sort(found)
	return found, nil
}

func discoverGateway(local string) (string, error) {
	var gateways []string
	if addr, err := netip.ParseAddr(local); err == nil && addr.Is4() && addr.IsLinkLocalUnicast() {
		fmt.Printf("  Looking for the ENET gateway on %s (UDP 6811)...\n", local)
		peers, e := identify(local, &net.UDPAddr{IP: net.IPv4(169, 254, 255, 255), Port: 6811}, 1800*time.Millisecond)
		if e != nil {
			fmt.Println("  Discovery failed:", e)
		}
		for _, peer := range peers {
			if peer != local && allowedIP(peer) && net.ParseIP(peer).IsLinkLocalUnicast() {
				gateways = append(gateways, peer)
			}
		}
	} else {
		fmt.Println("  Automatic discovery requires a 169.254.x.x adapter. Manual mode selected.")
	}
	return chooseGateway(local, gateways, ask)
}

func chooseGateway(local string, found []string, askUser func(string) string) (string, error) {
	prompt := "  Gateway IPv4 (Enter cancels) > "
	switch len(found) {
	case 0:
		fmt.Println("  No gateway identified. Check the wired adapter and ignition, or enter a known gateway.")
	case 1:
		prompt = "  Detected gateway IPv4 [" + found[0] + "] > "
	default:
		fmt.Println("  Multiple gateways. Enter the correct address:", strings.Join(found, ", "))
	}
	host := strings.TrimSpace(askUser(prompt))
	if host == "" && len(found) == 1 {
		host = found[0]
	}
	if host == "" {
		return "", errors.New("no gateway selected. No diagnostic requests sent")
	}
	if !allowedIP(host) || host == local {
		return "", errors.New("enter the car gateway IPv4 address, distinct from the selected adapter")
	}
	return host, nil
}
