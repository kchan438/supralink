//go:build android

package main

import (
	"encoding/binary"
	"errors"
	"net/netip"
	"os"
	"strings"
	"syscall"
)

// The Android app writes the phone's DNS servers to this file. Without it,
// Go's own resolver finds no server on Android and no release can be listed.
func init() { usePhoneDNS(os.Getenv("SUPRALINK_DNS_FILE")) }

// phoneLinks lists the phone's IPv4 addresses the way Android's own C library
// does. Go's net.Interfaces binds a netlink socket, which Android 11 and later
// refuse to apps; asking for the addresses without binding is allowed.
func phoneLinks() ([]phoneLink, error) {
	fd, err := syscall.Socket(syscall.AF_NETLINK, syscall.SOCK_RAW|syscall.SOCK_CLOEXEC, syscall.NETLINK_ROUTE)
	if err != nil {
		return nil, os.NewSyscallError("socket", err)
	}
	defer syscall.Close(fd)
	request := make([]byte, syscall.NLMSG_HDRLEN+syscall.SizeofRtGenmsg)
	binary.NativeEndian.PutUint32(request[0:], uint32(len(request)))
	binary.NativeEndian.PutUint16(request[4:], syscall.RTM_GETADDR)
	binary.NativeEndian.PutUint16(request[6:], syscall.NLM_F_DUMP|syscall.NLM_F_REQUEST)
	binary.NativeEndian.PutUint32(request[8:], 1)
	request[syscall.NLMSG_HDRLEN] = syscall.AF_INET
	if err := syscall.Sendto(fd, request, 0, &syscall.SockaddrNetlink{Family: syscall.AF_NETLINK}); err != nil {
		return nil, os.NewSyscallError("sendto", err)
	}
	var links []phoneLink
	buffer := make([]byte, 64<<10)
	for {
		n, _, err := syscall.Recvfrom(fd, buffer, 0)
		if err != nil {
			return nil, os.NewSyscallError("recvfrom", err)
		}
		messages, err := syscall.ParseNetlinkMessage(buffer[:n])
		if err != nil {
			return nil, err
		}
		for _, message := range messages {
			if message.Header.Seq != 1 {
				continue
			}
			switch message.Header.Type {
			case syscall.NLMSG_DONE:
				return links, nil
			case syscall.NLMSG_ERROR:
				return nil, errors.New("the phone did not list its network addresses")
			case syscall.RTM_NEWADDR:
				if link, ok := addressLink(&message); ok {
					links = append(links, link)
				}
			}
		}
	}
}

func addressLink(message *syscall.NetlinkMessage) (phoneLink, bool) {
	if len(message.Data) < syscall.SizeofIfAddrmsg || message.Data[0] != syscall.AF_INET {
		return phoneLink{}, false
	}
	attributes, err := syscall.ParseNetlinkRouteAttr(message)
	if err != nil {
		return phoneLink{}, false
	}
	var link phoneLink
	var address, local netip.Addr
	for _, attribute := range attributes {
		switch attribute.Attr.Type {
		case syscall.IFA_ADDRESS:
			address, _ = netip.AddrFromSlice(attribute.Value)
		case syscall.IFA_LOCAL:
			local, _ = netip.AddrFromSlice(attribute.Value)
		case syscall.IFA_LABEL:
			link.name = strings.TrimRight(string(attribute.Value), "\x00")
		}
	}
	// On a point-to-point link IFA_ADDRESS is the peer; IFA_LOCAL is always this phone.
	if local.IsValid() {
		address = local
	}
	if !address.Is4() || address.IsLoopback() || link.name == "" {
		return phoneLink{}, false
	}
	link.local = netip.PrefixFrom(address, int(message.Data[1]))
	return link, true
}
