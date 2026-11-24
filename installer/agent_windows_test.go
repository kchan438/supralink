package main

import (
	"fmt"
	"os"
	"testing"
	"time"

	"golang.org/x/crypto/ssh/agent"
	"golang.org/x/sys/windows"
)

func TestSupraLinkWindowsAgentPipe(t *testing.T) {
	name := fmt.Sprintf(`\\.\pipe\supralink-agent-test-%d-%d`, os.Getpid(), time.Now().UnixNano())
	path, err := windows.UTF16PtrFromString(name)
	if err != nil {
		t.Fatal(err)
	}
	h, err := windows.CreateNamedPipe(path, windows.PIPE_ACCESS_DUPLEX|windows.FILE_FLAG_FIRST_PIPE_INSTANCE,
		windows.PIPE_TYPE_BYTE|windows.PIPE_REJECT_REMOTE_CLIENTS, 1, 4096, 4096, 0, nil)
	if err != nil {
		t.Fatal(err)
	}
	server := os.NewFile(uintptr(h), name)
	defer server.Close()
	client, err := openAgentPipe(name)
	if err != nil {
		t.Fatal(err)
	}
	defer client.Close()
	if err := windows.ConnectNamedPipe(h, nil); err != nil && err != windows.ERROR_PIPE_CONNECTED {
		t.Fatal(err)
	}
	go agent.ServeAgent(agent.NewKeyring(), server)
	if err := client.SetDeadline(time.Now().Add(2 * time.Second)); err != nil {
		t.Fatal(err)
	}
	identities, err := agent.NewClient(client).List()
	if err != nil || len(identities) != 0 {
		t.Fatalf("querying the simulated key agent: %v", err)
	}
}
