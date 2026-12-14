package main

import (
	"net/netip"
	"os"
	"path/filepath"
	"slices"
	"testing"
)

func TestPhoneTiers(t *testing.T) {
	link := func(name, prefix string) phoneLink { return phoneLink{name, netip.MustParsePrefix(prefix)} }
	tiers := phoneTiers([]phoneLink{
		link("rmnet_data0", "10.64.1.2/30"),
		link("v4-rmnet_data0", "192.0.0.4/32"),
		link("wlan0", "192.168.1.20/24"),
		link("eth0", "10.13.27.137/24"),
		link("eth1", "169.254.211.110/16"),
		link("tun0", "10.8.0.2/24"),
	}, "169.254.21.3")
	if len(tiers) != 3 {
		t.Fatalf("got %d tiers, want fixed, wired and wireless", len(tiers))
	}
	fixed := []endpoint{{Head: "169.254.199.119", Gateway: "169.254.21.3", Local: "169.254.211.110"},
		{Head: "169.254.199.99", Gateway: "169.254.21.3", Local: "169.254.211.110"}}
	if !slices.Equal(tiers[0], fixed) {
		t.Fatalf("fixed tier %v", tiers[0])
	}
	for i, want := range []struct {
		local, first, last string
	}{{"10.13.27.137", "10.13.27.1", "10.13.27.254"}, {"192.168.1.20", "192.168.1.1", "192.168.1.254"}} {
		tier := tiers[i+1]
		if len(tier) != 253 || tier[0].Head != want.first || tier[252].Head != want.last {
			t.Fatalf("tier %d has %d hosts from %s to %s", i+1, len(tier), tier[0].Head, tier[len(tier)-1].Head)
		}
		for _, candidate := range tier {
			if candidate.Head == want.local || candidate.Local != want.local || candidate.Gateway != "169.254.21.3" {
				t.Fatalf("bad candidate %+v", candidate)
			}
		}
	}
	small := phoneTiers([]phoneLink{link("rndis0", "10.0.0.2/30")}, "169.254.21.3")
	if len(small) != 1 || len(small[0]) != 2 || small[0][0].Head != "10.0.0.1" || small[0][1].Head != "10.0.0.3" {
		t.Fatalf("a /30 gives %v", small)
	}
	// The phone's own addresses on other interfaces of the same subnet are not head units.
	shared := phoneTiers([]phoneLink{link("eth0", "10.0.2.15/24"), link("wlan0", "10.0.2.16/24")}, "169.254.21.3")
	for _, tier := range shared {
		for _, candidate := range tier {
			if candidate.Head == "10.0.2.15" || candidate.Head == "10.0.2.16" {
				t.Fatalf("own address %s is a candidate", candidate.Head)
			}
		}
	}
	if got := phoneTiers([]phoneLink{link("rmnet0", "10.1.1.1/24"), link("wlan0", "8.8.8.8/24")}, "169.254.21.3"); len(got) != 0 {
		t.Fatalf("mobile data and public addresses gave %v", got)
	}
}

func TestPhoneDNSServers(t *testing.T) {
	path := filepath.Join(t.TempDir(), "dns")
	if got := phoneDNSServers(path); got != nil {
		t.Fatalf("missing file gave %v", got)
	}
	text := "8.8.8.8\n not an address \n 2001:4860:4860::8888\nfe80::1%wlan0\n\n"
	if err := os.WriteFile(path, []byte(text), 0600); err != nil {
		t.Fatal(err)
	}
	want := []string{"8.8.8.8", "2001:4860:4860::8888", "fe80::1%wlan0"}
	if got := phoneDNSServers(path); !slices.Equal(got, want) {
		t.Fatalf("got %v, want %v", got, want)
	}
}

func TestPhoneBroadcastAddress(t *testing.T) {
	for prefix, want := range map[string]string{
		"169.254.12.34/16": "169.254.255.255",
		"10.13.27.137/24":  "10.13.27.255",
		"192.168.42.1/23":  "192.168.43.255",
	} {
		if got := broadcastAddress(netip.MustParsePrefix(prefix)).String(); got != want {
			t.Fatalf("%s: broadcast %s, want %s", prefix, got, want)
		}
	}
}
