package main

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"errors"
	"io"
	"net"
	"os"
	"strings"
	"testing"

	"golang.org/x/crypto/ssh"
	"golang.org/x/crypto/ssh/agent"
)

func TestSupraLinkAgentLogin(t *testing.T) {
	_, hostKey, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	host, err := ssh.NewSignerFromKey(hostKey)
	if err != nil {
		t.Fatal(err)
	}
	fp := ssh.FingerprintSHA256(host.PublicKey())
	_, authorizedKey, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	authorized, err := ssh.NewSignerFromKey(authorizedKey)
	if err != nil {
		t.Fatal(err)
	}
	keys := agent.NewKeyring()
	if err := keys.Add(agent.AddedKey{PrivateKey: authorizedKey}); err != nil {
		t.Fatal(err)
	}

	for _, tc := range []struct {
		name, pin, password                       string
		haveAgent, acceptsNone, wantOK, wantAgent bool
	}{
		{"trusted key", fp, "", true, false, true, true},
		{"key belongs to a different vehicle", fp, "", true, false, false, true},
		{"unconfirmed peer", "", "", true, false, false, false},
		{"changed peer", "different", "", true, false, false, false},
		{"already enabled without a key", fp, "", false, true, true, false},
		{"no agent available", fp, "", false, false, false, true},
		{"owner-entered password", fp, "test login", false, false, true, false},
		{"rejected password", fp, "invalid", false, false, false, false},
	} {
		t.Run(tc.name, func(t *testing.T) {
			cfg := &ssh.ServerConfig{NoClientAuth: tc.acceptsNone,
				PublicKeyCallback: func(_ ssh.ConnMetadata, signer ssh.PublicKey) (*ssh.Permissions, error) {
					if tc.wantOK && bytes.Equal(authorized.PublicKey().Marshal(), signer.Marshal()) {
						return nil, nil
					}
					return nil, errors.New("unknown key")
				},
				PasswordCallback: func(_ ssh.ConnMetadata, password []byte) (*ssh.Permissions, error) {
					if string(password) == "test login" {
						return nil, nil
					}
					return nil, errors.New("login rejected")
				},
			}
			cfg.AddHostKey(host)
			// SSH peers may both write their identification before reading.
			// Give each direction an independent buffer without opening a TCP port.
			conn, left := net.Pipe()
			right, peer := net.Pipe()
			go func() { defer right.Close(); _, _ = io.Copy(right, left) }()
			go func() { defer left.Close(); _, _ = io.Copy(left, right) }()
			done := make(chan struct{})
			go func() {
				defer close(done)
				defer peer.Close()
				server, _, _, err := ssh.NewServerConn(peer, cfg)
				if err == nil {
					server.Close()
				}
			}()
			attempted := false
			open := func() (agentConnection, error) {
				attempted = true
				if !tc.haveAgent {
					return nil, os.ErrNotExist
				}
				client, peer := net.Pipe()
				go func() { defer peer.Close(); agent.ServeAgent(keys, peer) }()
				return client, nil
			}
			client, _, observed, err := sshHandshake(conn, vehicleInput{Head: "127.0.0.1", Fingerprint: tc.pin, ServicePassword: tc.password}, open)
			if client != nil {
				client.Close()
			}
			<-done
			if (err == nil) != tc.wantOK || attempted != tc.wantAgent || observed != fp {
				t.Fatalf("login error %v, key agent used %v, observed %q", err, attempted, observed)
			}
		})
	}
}

func TestSupraLinkOfflineKeyCheck(t *testing.T) {
	keys := agent.NewKeyring()
	open := func() (agentConnection, error) {
		client, server := net.Pipe()
		go func() { defer server.Close(); agent.ServeAgent(keys, server) }()
		return client, nil
	}
	if !strings.Contains(localKeyStatus(open), "no keys loaded") {
		t.Fatal("empty agent was not identified")
	}
	_, key, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	if err := keys.Add(agent.AddedKey{PrivateKey: key}); err != nil {
		t.Fatal(err)
	}
	if !strings.Contains(localKeyStatus(open), "has a key available") {
		t.Fatal("an available key was not reported")
	}
	if !strings.Contains(localKeyStatus(func() (agentConnection, error) { return nil, os.ErrNotExist }), "no available SSH agent") {
		t.Fatal("an absent agent was not identified")
	}
}
