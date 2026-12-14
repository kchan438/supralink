package main

import (
	"bufio"
	"context"
	"errors"
	"fmt"
	"io"
	"net"
	"net/netip"
	"os"
	"runtime"
	"sort"
	"strings"
	"sync"
	"time"
)

// onPhone is true in the Android app. A phone reaches the head unit over
// Ethernet tethering, an ENET adapter or Wi-Fi, never through the diagnostic
// gateway. Like an install over MHD Wi-Fi, it finds the head unit by its SSH
// port and skips the gateway check; the dashboard reads over MOST first.
var onPhone = runtime.GOOS == "android"

// phoneLink is an IPv4 address of one of the phone's network interfaces.
type phoneLink struct {
	name  string
	local netip.Prefix
}

// Interfaces of mobile data, VPNs and the system's own plumbing.
var phoneSkipped = []string{"rmnet", "r_rmnet", "rev_rmnet", "ccmni", "seth", "v4-", "clat", "epdg", "pdp",
	"dummy", "tun", "ipsec", "ifb", "sit", "ip6", "p2p", "aware", "nan", "lo"}

// Interfaces of a cable: an Ethernet adapter, also when the phone shares its
// connection over it, and USB or Bluetooth tethering.
var phoneWired = []string{"eth", "en", "usb", "rndis", "ncm", "bt-pan"}

func hasAnyPrefix(name string, prefixes []string) bool {
	for _, prefix := range prefixes {
		if strings.HasPrefix(name, prefix) {
			return true
		}
	}
	return false
}

// phoneTiers lists where a phone may reach the head unit, best first: the
// head unit's fixed ENET addresses when the phone has a link-local address,
// then the other hosts of the /24 of each wired or tethered interface, then
// those of Wi-Fi and the hotspot. A head unit that is a client of the phone's
// Ethernet tethering has an address that the phone handed out.
func phoneTiers(links []phoneLink, gateway string) [][]endpoint {
	own := map[netip.Addr]bool{}
	for _, link := range links {
		own[link.local.Addr()] = true
	}
	var fixed, wired, wireless []endpoint
	for _, link := range links {
		name := strings.ToLower(link.name)
		local := link.local.Addr()
		if _, err := usableIP(local.String()); err != nil || hasAnyPrefix(name, phoneSkipped) {
			continue
		}
		if local.IsLinkLocalUnicast() {
			for _, head := range []string{"169.254.199.119", "169.254.199.99"} {
				if !own[netip.MustParseAddr(head)] {
					fixed = append(fixed, endpoint{Head: head, Gateway: gateway, Local: local.String()})
				}
			}
			continue
		}
		var hosts []endpoint
		octets := local.As4()
		for last := 1; last < 255; last++ {
			octets[3] = byte(last)
			host := netip.AddrFrom4(octets)
			if !own[host] && link.local.Contains(host) {
				hosts = append(hosts, endpoint{Head: host.String(), Gateway: gateway, Local: local.String()})
			}
		}
		if hasAnyPrefix(name, phoneWired) {
			wired = append(wired, hosts...)
		} else {
			wireless = append(wireless, hosts...)
		}
	}
	var tiers [][]endpoint
	for _, tier := range [][]endpoint{fixed, wired, wireless} {
		if len(tier) > 0 {
			tiers = append(tiers, tier)
		}
	}
	return tiers
}

// answersSSH returns the candidates whose SSH port accepts a connection.
func answersSSH(candidates []endpoint, limit time.Duration) []endpoint {
	var found []endpoint
	var mutex sync.Mutex
	for start := 0; start < len(candidates); start += 48 {
		var group sync.WaitGroup
		for _, candidate := range candidates[start:min(start+48, len(candidates))] {
			group.Go(func() {
				conn, err := enetDial(candidate.Local, candidate.Head, "22", limit)
				if err != nil {
					return
				}
				conn.Close()
				mutex.Lock()
				found = append(found, candidate)
				mutex.Unlock()
			})
		}
		group.Wait()
	}
	return found
}

func findHeadOnPhone(gateway string) (endpoint, error) {
	links, err := phoneLinks()
	if err != nil {
		return endpoint{}, err
	}
	for _, tier := range phoneTiers(links, gateway) {
		found := answersSSH(tier, 600*time.Millisecond)
		if len(found) == 1 {
			return found[0], nil
		}
		if len(found) > 1 {
			heads := make([]string, 0, len(found))
			for _, peer := range found {
				heads = append(heads, peer.Head)
			}
			sort.Strings(heads)
			return endpoint{}, fmt.Errorf("Several devices answered on the SSH port. Enter your head unit IP in Connection settings. Found %s.", strings.Join(heads, ", "))
		}
	}
	return endpoint{}, errors.New("No head unit with SSH enabled answered. Connect this phone to the car as you do to turn on SSH access, or enter the head unit IP in Connection settings.")
}

// phoneDNSServers reads the name servers that the Android app writes for the
// phone's current network, one address per line. Go cannot ask Android itself.
func phoneDNSServers(path string) []string {
	file, err := os.Open(path)
	if err != nil {
		return nil
	}
	defer file.Close()
	var servers []string
	scanner := bufio.NewScanner(io.LimitReader(file, 4096))
	for scanner.Scan() && len(servers) < 8 {
		if addr, err := netip.ParseAddr(strings.TrimSpace(scanner.Text())); err == nil {
			servers = append(servers, addr.String())
		}
	}
	return servers
}

// usePhoneDNS sends every name lookup to the servers in path, read again for
// each lookup so that a change of network applies at once.
func usePhoneDNS(path string) {
	if path == "" {
		return
	}
	var dialer net.Dialer
	net.DefaultResolver = &net.Resolver{PreferGo: true, Dial: func(ctx context.Context, network, _ string) (net.Conn, error) {
		err := errors.New("this phone reports no DNS server")
		for _, server := range phoneDNSServers(path) {
			var conn net.Conn
			if conn, err = dialer.DialContext(ctx, network, net.JoinHostPort(server, "53")); err == nil {
				return conn, nil
			}
		}
		return nil, err
	}}
}
