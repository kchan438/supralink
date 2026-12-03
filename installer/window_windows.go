//go:build windows

package main

import (
	"context"
	"net/http"
	"path/filepath"

	webview "github.com/jchv/go-webview2"
	"github.com/jchv/go-webview2/webviewloader"
	"golang.org/x/sys/windows"
)

func openAppWindow(url, cache string) {
	displayError := func(message string) {
		text, _ := windows.UTF16PtrFromString(message)
		title, _ := windows.UTF16PtrFromString("SupraLink Installer")
		windows.MessageBox(0, text, title, windows.MB_ICONERROR)
	}
	if version, err := webviewloader.GetInstalledVersion(); err != nil || version == "" {
		displayError("Install the Microsoft Edge WebView2 Evergreen Runtime, then reopen SupraLink from Start.")
		return
	}
	w := webview.NewWithOptions(webview.WebViewOptions{
		DataPath: filepath.Join(cache, "SupraLink", "WebView2"), AutoFocus: true,
		WindowOptions: webview.WindowOptions{Title: "SupraLink Installer", Width: 1120, Height: 820, Center: true},
	})
	if w == nil {
		displayError("Could not open the SupraLink window. Check the WebView2 Runtime and reopen SupraLink.")
		return
	}
	defer w.Destroy()
	w.Navigate(url)
	w.Run()
}

func serveApp(server *http.Server, url, cache string, serve func()) {
	go serve()
	openAppWindow(url, cache)
	// Closing the window lets an in-flight vehicle operation finish.
	_ = server.Shutdown(context.Background())
}
