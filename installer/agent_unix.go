//go:build !windows

package main

import (
	"net"
	"os"
	"time"
)

func openLocalAgent() (agentConnection, error) {
	path := os.Getenv("SSH_AUTH_SOCK")
	if path == "" {
		return nil, os.ErrNotExist
	}
	return net.DialTimeout("unix", path, time.Second)
}
