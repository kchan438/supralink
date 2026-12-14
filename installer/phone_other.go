//go:build !android

package main

import (
	"net"
	"net/netip"
)

func phoneLinks() ([]phoneLink, error) {
	interfaces, err := net.Interfaces()
	if err != nil {
		return nil, err
	}
	var links []phoneLink
	for _, iface := range interfaces {
		if iface.Flags&net.FlagUp == 0 || iface.Flags&net.FlagLoopback != 0 {
			continue
		}
		addrs, err := iface.Addrs()
		if err != nil {
			continue
		}
		for _, addr := range addrs {
			if prefix, err := netip.ParsePrefix(addr.String()); err == nil && prefix.Addr().Is4() {
				links = append(links, phoneLink{iface.Name, prefix})
			}
		}
	}
	return links, nil
}
