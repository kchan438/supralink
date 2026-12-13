//go:build scanner

package main

import (
	"bufio"
	"errors"
	"flag"
	"fmt"
	"net"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"golang.org/x/crypto/ssh"
	"golang.org/x/crypto/ssh/agent"
	"golang.org/x/sys/windows"
)

var input = bufio.NewReader(os.Stdin)

func ask(label string) string {
	fmt.Print(label)
	s, _ := input.ReadString('\n')
	return strings.TrimSpace(s)
}
func password() (string, error) {
	fd := windows.Handle(os.Stdin.Fd())
	var mode uint32
	if e := windows.GetConsoleMode(fd, &mode); e != nil {
		return "", errors.New("open the scanner in a Windows console for hidden password entry")
	}
	if e := windows.SetConsoleMode(fd, mode&^windows.ENABLE_ECHO_INPUT); e != nil {
		return "", e
	}
	defer windows.SetConsoleMode(fd, mode)
	fmt.Print("  SSH password (hidden) > ")
	value, e := input.ReadString('\n')
	fmt.Println()
	return strings.TrimRight(value, "\r\n"), e
}

func headKeyCallback(conn net.Conn, host string, verified *bool) ssh.HostKeyCallback {
	var pinned ssh.HostKeyCallback
	return func(address string, remote net.Addr, key ssh.PublicKey) error {
		// SSH calls us again on rekey. Only the initially approved key is valid.
		if pinned != nil {
			return pinned(address, remote, key)
		}
		conn.SetDeadline(time.Now().Add(2 * time.Minute))
		fmt.Printf("\n  Head unit   %s\n  Host key    %s\n", host, ssh.FingerprintSHA256(key))
		if ask("  Compare with your trusted head-unit fingerprint. Type YES if it matches > ") != "YES" {
			return errors.New("host key not confirmed")
		}
		pinned = ssh.FixedHostKey(key)
		*verified = true
		return nil
	}
}

func connectHead(local, host string) (*head, error) {
	conn, e := dial(local, host, "22")
	if e != nil {
		return nil, e
	}
	defer func() {
		if conn != nil {
			conn.Close()
		}
	}()
	conn.SetDeadline(time.Now().Add(12 * time.Second))
	config := &ssh.ClientConfig{User: "root"}
	config.KeyExchanges = append(ssh.SupportedAlgorithms().KeyExchanges, "diffie-hellman-group14-sha1", "diffie-hellman-group1-sha1")
	config.Ciphers = append(ssh.SupportedAlgorithms().Ciphers, "aes128-cbc", "aes256-cbc", "3des-cbc")
	config.MACs = append(ssh.SupportedAlgorithms().MACs, "hmac-sha1", "hmac-sha1-96")
	config.HostKeyAlgorithms = append(ssh.SupportedAlgorithms().HostKeys, "ssh-rsa", "ssh-dss")
	var pipe *os.File
	defer func() {
		if pipe != nil {
			pipe.Close()
		}
	}()
	verified := false
	config.HostKeyCallback = headKeyCallback(conn, host, &verified)
	config.Auth = []ssh.AuthMethod{
		ssh.PublicKeysCallback(func() ([]ssh.Signer, error) {
			if !verified {
				return nil, errors.New("missing host verification")
			}
			name, _ := windows.UTF16PtrFromString(`\\.\pipe\openssh-ssh-agent`)
			h, err := windows.CreateFile(name, windows.GENERIC_READ|windows.GENERIC_WRITE, 0, nil, windows.OPEN_EXISTING, windows.SECURITY_SQOS_PRESENT|windows.SECURITY_IDENTIFICATION|windows.FILE_FLAG_OVERLAPPED, 0)
			if err != nil {
				return nil, nil
			}
			pipe = os.NewFile(uintptr(h), "OpenSSH agent")
			if pipe.SetDeadline(time.Now().Add(5*time.Second)) != nil {
				return nil, nil
			}
			signers, _ := agent.NewClient(pipe).Signers()
			return signers, nil
		}),
		ssh.PasswordCallback(func() (string, error) {
			if !verified {
				return "", errors.New("missing host verification")
			}
			return password()
		}),
	}
	client, ch, req, e := ssh.NewClientConn(conn, net.JoinHostPort(host, "22"), config)
	if e != nil {
		return nil, e
	}
	h := &head{Client: ssh.NewClient(client, ch, req), conn: conn}
	conn = nil
	return h, nil
}

type adapter struct{ name, ip string }

func adapters() []adapter {
	var result []adapter
	devices, _ := net.Interfaces()
	for _, dev := range devices {
		if dev.Flags&net.FlagUp == 0 || dev.Flags&net.FlagLoopback != 0 {
			continue
		}
		addrs, _ := dev.Addrs()
		for _, a := range addrs {
			addr, ok := a.(*net.IPNet)
			if !ok {
				continue
			}
			ip := addr.IP.String()
			if allowedIP(ip) {
				result = append(result, adapter{dev.Name, ip})
			}
		}
	}
	return result
}

func launch(mode, dir string) error {
	if mode == "adapters" {
		count := 0
		for _, a := range adapters() {
			if strings.HasPrefix(a.ip, "169.254.") {
				fmt.Printf("  Link-local candidate: %s (%s)\n", a.name, a.ip)
				count++
			}
		}
		if count == 0 {
			fmt.Println("  No 169.254.x.x adapter detected. Check the ENET cable or select your configured private adapter in the menu.")
		}
		return nil
	}
	if mode == "demo" {
		fmt.Println("  SIMULATED   /   No vehicle connection")
		path, e := survey(dir, "SIMULATED", demoRead)
		if path != "" {
			fmt.Println("  Saved", path)
		}
		return e
	}
	if mode != "most" && mode != "hsfz" {
		return errors.New("choose most, hsfz, demo or adapters")
	}
	list := adapters()
	if len(list) == 0 {
		return errors.New("no active private IPv4 adapters. Check the ENET cable")
	}
	choice := ""
	for i, a := range list {
		fmt.Printf("  %2d   %-28s %s\n", i+1, a.name, a.ip)
		if strings.HasPrefix(a.ip, "169.254.") {
			if choice == "" {
				choice = strconv.Itoa(i + 1)
			} else {
				choice = "-"
			}
		}
	}
	if choice == "-" {
		choice = ""
	}
	prompt := "  Wired ENET adapter number"
	if choice != "" {
		prompt += " [" + choice + "]"
	}
	s := ask(prompt + " > ")
	if s == "" {
		s = choice
	}
	index, _ := strconv.Atoi(s)
	if index < 1 || index > len(list) {
		return errors.New("no wired adapter selected")
	}
	local := list[index-1].ip
	target := "169.254.199.119"
	if mode == "most" {
		if v := ask("  Head unit IPv4 [" + target + "] > "); v != "" {
			target = v
		}
		if !allowedIP(target) {
			return errors.New("expected a private or link-local IPv4 address")
		}
		fmt.Printf("\n  MOST only   %s -> %s:22\n", local, target)
	} else {
		fmt.Printf("\n  HSFZ only   %s   /   gateway discovery after confirmation\n", local)
	}
	fmt.Println("  Park with ignition ON. iDrive alone may be awake while the DME sleeps.")
	fmt.Println("  Close gauges and other diagnostic apps before scanning.")
	if mode == "most" {
		fmt.Println("  This runs a temporary read-only helper on NBTevo_T24081I over SSH.")
	}
	if ask("  Type PARKED to start or Enter to cancel > ") != "PARKED" {
		return errors.New("cancelled before connecting")
	}
	fmt.Println("  Ctrl+C stops after the current request.")
	var path string
	var e error
	if mode == "most" {
		h, err := connectHead(local, target)
		if err != nil {
			return fmt.Errorf("head-unit SSH: %w", err)
		}
		defer h.Close()
		path, e = h.scan(dir)
	} else {
		gateway, err := discoverGateway(local)
		if err != nil {
			return err
		}
		fmt.Printf("  HSFZ only   %s -> %s:6801\n", local, gateway)
		connect := func() (net.Conn, error) {
			socket, err := dial(local, gateway, "6801")
			if err != nil {
				return nil, fmt.Errorf("HSFZ TCP connection failed before sending a DME request. Check the gateway address, ENET adapter and ignition. %w", err)
			}
			return socket, nil
		}
		path, e = hsfzSurvey(dir, connect)
	}
	if path != "" {
		fmt.Println("  Saved", path)
	}
	return e
}

func hsfzSurvey(dir string, connect func() (net.Conn, error)) (string, error) {
	c, err := connect()
	if err != nil {
		return "", err
	}
	fmt.Println("  Gateway TCP connected. Checking engine RPM.")
	defer func() {
		if c != nil {
			c.Close()
		}
	}()
	return survey(dir, "HSFZ", func(q string) (sample, error) {
		if c == nil {
			var err error
			c, err = connect()
			if err != nil {
				return sample{}, fmt.Errorf("%w: %w", errNotSent, err)
			}
		}
		result, err := hsfzRead(c, q)
		var ne net.Error
		if errors.As(err, &ne) && ne.Timeout() {
			c.Close()
			c = nil
			result.Issue = "Timeout"
			return result, nil
		}
		return result, err
	})
}

func main() {
	mode := flag.String("mode", "", "most | hsfz | demo | adapters")
	home, _ := os.UserHomeDir()
	dir := flag.String("out", filepath.Join(home, "Documents", "SupraLink Scans"), "folder for local Excel and JSONL files")
	flag.Parse()
	fmt.Println("\n  SUPRALINK    /    B58 DIAGNOSTIC SCANNER    /    v0.1.3")
	fmt.Println("  543 enhanced DIDs     35 standard PIDs     33 PT-CAN references")
	interactive := *mode == ""
	if interactive {
		fmt.Println("\n  1    MOST via head-unit SSH    (wired ENET)")
		fmt.Println("  2    HSFZ via gateway          (separate run)")
		fmt.Println("  3    Offline demonstration     (synthetic)")
		fmt.Println("  4    Check for local ENET adapters")
		fmt.Println("  Q    Quit")
		switch strings.ToLower(ask("\n  Select [1] > ")) {
		case "1", "":
			*mode = "most"
		case "2":
			*mode = "hsfz"
		case "3":
			*mode = "demo"
		case "4":
			*mode = "adapters"
		default:
			return
		}
	}
	err := launch(*mode, *dir)
	if err != nil {
		fmt.Println("\n  Stopped:", err)
	}
	if interactive {
		ask("\n  Press Enter to close. ")
	}
	if err != nil {
		os.Exit(1)
	}
}
