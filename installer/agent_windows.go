package main

import (
	"os"

	"golang.org/x/sys/windows"
)

func openLocalAgent() (agentConnection, error) {
	return openAgentPipe(`\\.\pipe\openssh-ssh-agent`)
}

func openAgentPipe(name string) (agentConnection, error) {
	path, err := windows.UTF16PtrFromString(name)
	if err != nil {
		return nil, err
	}
	handle, err := windows.CreateFile(path, windows.GENERIC_READ|windows.GENERIC_WRITE, 0, nil,
		windows.OPEN_EXISTING, windows.SECURITY_SQOS_PRESENT|windows.SECURITY_IDENTIFICATION|windows.FILE_FLAG_OVERLAPPED, 0)
	if err != nil {
		return nil, err
	}
	return os.NewFile(uintptr(handle), name), nil
}
