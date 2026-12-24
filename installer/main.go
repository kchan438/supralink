package main

import (
	"context"
	"crypto/rand"
	"embed"
	"encoding/hex"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"
)

//go:embed index.html
var page embed.FS

func main() {
	noBrowser := flag.Bool("no-browser", false, "print the local app URL for development")
	flag.Parse()
	listener, err := net.Listen("tcp4", "127.0.0.1:0")
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	var entropy [24]byte
	if _, err = rand.Read(entropy[:]); err != nil {
		listener.Close()
		os.Exit(1)
	}
	prefix := "/" + hex.EncodeToString(entropy[:]) + "/"
	host := listener.Addr().String()
	origin := "http://" + host
	url := origin + prefix
	cacheDir, err := os.UserCacheDir()
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	downloads := offlineStore{root: filepath.Join(cacheDir, "SupraLink"), api: githubRepoAPI, folder: userDownloads(), client: &http.Client{
		Timeout: 90 * time.Second, CheckRedirect: func(req *http.Request, via []*http.Request) error {
			if len(via) >= 10 || req.URL.Scheme != "https" {
				return fmt.Errorf("invalid GitHub redirect")
			}
			if req.URL.Host != via[0].URL.Host {
				req.Header.Del("Authorization")
			}
			return nil
		},
	}}
	var library, vehicle sync.Mutex
	mux := http.NewServeMux()
	html, _ := page.ReadFile("index.html")
	mux.HandleFunc(prefix, func(w http.ResponseWriter, r *http.Request) {
		if r.Host != host {
			http.Error(w, "Invalid host", 403)
			return
		}
		w.Header().Set("Cache-Control", "no-store")
		w.Header().Set("Referrer-Policy", "no-referrer")
		w.Header().Set("X-Frame-Options", "DENY")
		w.Header().Set("X-Content-Type-Options", "nosniff")
		w.Header().Set("Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'")
		if r.URL.Path == prefix && r.Method == "GET" {
			w.Header().Set("Content-Type", "text/html; charset=utf-8")
			_, _ = w.Write(html)
			return
		}
		if r.Method != "POST" || r.Header.Get("Origin") != origin ||
			!strings.HasPrefix(r.Header.Get("Content-Type"), "application/json") {
			http.Error(w, "Invalid local app request", 403)
			return
		}
		reply := func(value any) {
			w.Header().Set("Content-Type", "application/json")
			_ = json.NewEncoder(w).Encode(value)
		}
		action := strings.TrimPrefix(r.URL.Path, prefix)
		switch action {
		case "offline", "releases", "download", "newest", "chart", "local":
			if !library.TryLock() {
				reply(offlineView{Message: "Another download library operation is running."})
				return
			}
			defer library.Unlock()
			var in struct {
				ID, Name string
				Data     []byte // A local dashboard ZIP, sent as base64
			}
			limit := int64(8192)
			if action == "local" {
				limit = localArchiveLimit/3*4 + 8192
			}
			if err := json.NewDecoder(http.MaxBytesReader(w, r.Body, limit)).Decode(&in); err != nil {
				message := "Invalid download request."
				if action == "local" {
					message = "Could not read the local build. Choose a ZIP file below 64 MB."
				}
				reply(downloads.view(message))
				return
			}
			var err error
			var message, chartResult, chartError, newestID, addedID string
			ctx, cancel := context.WithTimeout(r.Context(), 3*time.Minute)
			defer cancel()
			switch action {
			case "releases":
				err = downloads.refreshReleases(ctx)
				if err == nil {
					if len(downloads.releases) == 0 {
						message = "No published installer packages are available."
					} else {
						message = "Release list refreshed."
					}
				}
			case "local":
				var added releaseOption
				added, err = downloads.importLocal(in.Name, in.Data)
				if err == nil {
					message = "Local build selected. This ZIP was imported from your PC."
					addedID = added.ID
				}
			case "chart":
				err = downloads.refreshChart(ctx)
				if err == nil {
					chartResult = "Chart updated"
				} else {
					chartError = err.Error()
				}
			case "download", "newest":
				var newest releaseOption
				if action == "newest" {
					newest, err = downloads.newestRelease(ctx)
					in.ID = newest.ID
				}
				if err == nil {
					err = downloads.download(ctx, in.ID)
				}
				if err == nil {
					if action == "newest" {
						newestID = newest.ID
						message = newest.Tag + " is the newest release. It is selected and saved for offline use."
					} else {
						message = "Release verified and saved for offline use."
					}
					if chartErr := downloads.refreshChart(ctx); chartErr != nil {
						chartError = chartErr.Error()
					} else {
						chartResult = "Chart updated"
					}
				}
			}
			if err != nil && action != "chart" {
				message = err.Error()
			}
			view := downloads.view(message)
			view.ChartResult, view.ChartError, view.NewestID, view.AddedID = chartResult, chartError, newestID, addedID
			view.NoConnection = errors.Is(err, errNoConnection)
			reply(view)
		case "local-keys":
			reply(inspection{Result: localKeyStatus(openLocalAgent)})
		case "install":
			if !vehicle.TryLock() {
				reply(outcome{Message: "Another vehicle operation is running."})
				return
			}
			defer vehicle.Unlock()
			var in request
			r.Body = http.MaxBytesReader(w, r.Body, 2048)
			decoder := json.NewDecoder(r.Body)
			decoder.DisallowUnknownFields()
			if err := decoder.Decode(&in); err != nil || decoder.Decode(new(any)) != io.EOF {
				reply(outcome{Message: "Choose your apps and try again."})
				return
			}
			build := bundledBuild()
			if !in.Uninstall {
				var err error
				build, err = downloads.build(in.DownloadID)
				if err != nil {
					reply(outcome{Message: err.Error()})
					return
				}
			}
			if !in.CheckOnly && r.Header.Get("Accept") == "application/x-ndjson" {
				w.Header().Set("Content-Type", "application/x-ndjson")
				enc := json.NewEncoder(w)
				in.progress = func(percent int, phase string) {
					_ = enc.Encode(struct {
						Percent int
						Phase   string
					}{percent, phase})
					_ = http.NewResponseController(w).Flush()
				}
				in.progress(0, "Connecting to the head unit")
				result := perform(in, build)
				_ = enc.Encode(struct{ Result outcome }{result})
				return
			}
			reply(perform(in, build))
		case "quit":
			if !library.TryLock() {
				reply(outcome{Message: "A download library operation is running."})
				return
			}
			if !vehicle.TryLock() {
				library.Unlock()
				reply(outcome{Message: "A vehicle operation is running."})
				return
			}
			// Reserve both operations until exit so a new install cannot start.
			reply(inspection{Result: "Installer closed."})
			time.AfterFunc(300*time.Millisecond, func() { os.Exit(0) })
		default:
			http.NotFound(w, r)
		}
	})
	server := http.Server{Handler: mux, ReadHeaderTimeout: 4 * time.Second, ReadTimeout: 6 * time.Second, WriteTimeout: 4 * time.Minute, IdleTimeout: 35 * time.Second, MaxHeaderBytes: 8192}
	fmt.Println(url)
	serve := func() { _ = server.Serve(listener) }
	if *noBrowser {
		serve()
		return
	}
	serveApp(&server, url, cacheDir, serve)
}
