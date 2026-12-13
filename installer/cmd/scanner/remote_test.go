//go:build scanner

package main

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"io"
	"net"
	"os"
	"strings"
	"testing"
	"time"

	"golang.org/x/crypto/ssh"
)

// Local protocol double. It never executes shell commands or loads the QNX payload.
func TestSSHSurveyAndCleanup(t *testing.T) {
	_, key, e := ed25519.GenerateKey(rand.Reader)
	if e != nil {
		t.Fatal(e)
	}
	signer, e := ssh.NewSignerFromKey(key)
	if e != nil {
		t.Fatal(e)
	}
	listener, e := net.Listen("tcp4", "127.0.0.1:0")
	if e != nil {
		t.Fatal(e)
	}
	defer listener.Close()
	done := make(chan []string, 1)
	go func() {
		var log []string
		defer func() { done <- log }()
		socket, err := listener.Accept()
		if err != nil {
			return
		}
		defer socket.Close()
		socket.SetDeadline(time.Now().Add(12 * time.Second))
		config := &ssh.ServerConfig{NoClientAuth: true}
		config.AddHostKey(signer)
		server, channels, requests, err := ssh.NewServerConn(socket, config)
		if err != nil {
			return
		}
		defer server.Close()
		go ssh.DiscardRequests(requests)
		var payload []byte
		for next := range channels {
			ch, reqs, err := next.Accept()
			if err != nil {
				return
			}
			req := <-reqs
			var exec struct{ Cmd string }
			if req == nil || req.Type != "exec" || ssh.Unmarshal(req.Payload, &exec) != nil {
				return
			}
			req.Reply(true, nil)
			cmd := exec.Cmd
			log = append(log, cmd)
			switch {
			case cmd == "uname -a":
				ch.Write([]byte("QNX hu-omap 6.5.0 armle"))
			case strings.Contains(cmd, "nbt_version"):
				ch.Write([]byte("NBTevo_T24081I"))
			case strings.Contains(cmd, "mkdir "):
			case strings.Contains(cmd, "cat > "):
				payload, _ = io.ReadAll(ch)
			case strings.Contains(cmd, "cat /var/"):
				ch.Write(payload)
			case strings.Contains(cmd, "chmod 700 "):
				key := make([]byte, 3)
				if _, err := io.ReadFull(ch, key); err != nil || !bytes.Equal(key, []byte{0x22, 0x48, 7}) {
					t.Error("RPM must be first")
					return
				}
				ch.Write([]byte{0, 0, 5, 0, 0, 0, 23, 0x62, 0x48, 7, 5, 0x26})
				if _, err := io.ReadFull(ch, key); err != nil {
					return
				}
				ch.Write([]byte{3, 0, 0, 0, 0, 0, 1}) // Link loss after one valid reply
			case strings.Contains(cmd, "rm -f "):
			default:
				t.Error("unexpected remote command")
				return
			}
			ch.SendRequest("exit-status", false, ssh.Marshal(struct{ Status uint32 }{0}))
			ch.Close()
		}
	}()
	socket, e := net.Dial("tcp4", listener.Addr().String())
	if e != nil {
		t.Fatal(e)
	}
	defer socket.Close()
	client, channels, reqs, e := ssh.NewClientConn(socket, listener.Addr().String(), &ssh.ClientConfig{User: "test", HostKeyCallback: ssh.FixedHostKey(signer.PublicKey())})
	if e != nil {
		t.Fatal(e)
	}
	h := head{Client: ssh.NewClient(client, channels, reqs), conn: socket}
	path, e := h.scan(t.TempDir())
	h.Close()
	seen := <-done
	if e == nil || !strings.Contains(e.Error(), "MOST link lost") || !strings.HasSuffix(path, "-partial.xlsx") {
		t.Fatalf("path %q error %v", path, e)
	}
	if len(seen) < 6 || !strings.Contains(seen[len(seen)-1], "rm -f ") || !strings.Contains(seen[len(seen)-2], "trap ") {
		t.Fatal(seen)
	}
	for _, cmd := range seen {
		if strings.Contains(cmd, "rmdir") || strings.Contains(cmd, "mkdir") || strings.Contains(cmd, "rm -r") {
			t.Error("cleanup must work without directory tools", cmd)
		}
		if (strings.Contains(cmd, "cat > ") || strings.Contains(cmd, "cat /var/")) && !strings.Contains(cmd, "trap ") {
			t.Error("no cleanup trap during staging")
		}
	}
	log, e := os.ReadFile(strings.TrimSuffix(path, "-partial.xlsx") + ".jsonl")
	if e != nil || !bytes.Contains(log, []byte("6248070526")) || bytes.Count(log, []byte("\n")) != 2 {
		t.Fatal(string(log), e)
	}
}
