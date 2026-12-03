//go:build !windows

package main

import (
	"net/http"
	"os/exec"
	"runtime"
)

func serveApp(server *http.Server, url, cache string, serve func()) {
	opener := "xdg-open"
	if runtime.GOOS == "darwin" {
		opener = "/usr/bin/open"
	}
	_ = exec.Command(opener, url).Start()
	serve()
}
