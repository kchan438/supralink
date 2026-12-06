package main

import (
	"bufio"
	"bytes"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
	"time"
)

func TestJournalPublicationHasExactlyOneWinner(t *testing.T) {
	dir := shellFixtureDir(t)
	lock := filepath.Join(dir, "public")
	results := make(chan string, 8)
	start := make(chan struct{})
	for i := 0; i < cap(results); i++ {
		id := fmt.Sprintf("SupraLink-v2 GaugeDeck-%016x\n", i)
		source := filepath.Join(dir, strconv.Itoa(i))
		if err := os.WriteFile(source, []byte(id), 0600); err != nil {
			t.Fatal(err)
		}
		go func() {
			<-start
			if exec.Command(hostJournalOps, "publish", source, lock).Run() == nil {
				results <- id
			} else {
				results <- ""
			}
		}()
	}
	close(start)
	var winners []string
	for i := 0; i < cap(results); i++ {
		if id := <-results; id != "" {
			winners = append(winners, id)
		}
	}
	content, err := os.ReadFile(lock)
	if err != nil || len(winners) != 1 || string(content) != winners[0] {
		t.Fatalf("published %q, winners %q, error %v", content, winners, err)
	}
}

func TestGuardIsReleasedWithChildStillRunning(t *testing.T) {
	dir := shellFixtureDir(t)
	guard := filepath.Join(dir, "guard")
	// The shell exits while a child still has a copy of the guard descriptor.
	out, err := exec.Command(hostJournalOps, "guard", guard, "/bin/sh", "-c",
		"sleep 30 </dev/null >/dev/null 2>&1 & echo $!").Output()
	if err != nil {
		t.Fatal(err)
	}
	pid, err := strconv.Atoi(strings.TrimSpace(string(out)))
	if err != nil {
		t.Fatal(err)
	}
	child, err := os.FindProcess(pid)
	if err != nil {
		t.Fatal(err)
	}
	defer child.Kill()
	if out, err := exec.Command(hostJournalOps, "guard", guard, "/bin/sh", "-c", "exit 0").CombinedOutput(); err != nil {
		t.Fatalf("child retained its parent's lock: %v %s", err, out)
	}
}

func TestStorageSyncFailureAroundJournalLink(t *testing.T) {
	dir := shellFixtureDir(t)
	// Exercise the native error branches on both sides of the real link syscall.
	helper := filepath.Join(dir, "journal-sync-fault")
	cc := exec.Command("cc", "-std=c99", "-Wall", "-Wextra", "-Werror", "-I", "native", "-x", "c", "-", "-o", helper)
	cc.Stdin = strings.NewReader(`#define _XOPEN_SOURCE 600
#include <unistd.h>
#include <stdlib.h>
#include <errno.h>
static int fault_at_sync(int fd) {
    static int call;
    if (++call == atoi(getenv("FAIL_SYNC"))) { errno = EIO; return -1; }
    return fsync(fd);
}
#define fsync fault_at_sync
#include "journal-lock.c"
`)
	if out, err := cc.CombinedOutput(); err != nil {
		t.Fatalf("build fsync fault fixture: %v %s", err, out)
	}
	record := filepath.Join(dir, "private")
	if err := os.WriteFile(record, []byte("complete journal"), 0600); err != nil {
		t.Fatal(err)
	}
	for _, tc := range []struct {
		attempt, code int
		linked        bool
	}{{1, 73, false}, {2, 1, true}} {
		lock := filepath.Join(dir, "lock")
		cmd := exec.Command(helper, "publish", record, lock)
		cmd.Env = append(os.Environ(), fmt.Sprintf("FAIL_SYNC=%d", tc.attempt))
		err := cmd.Run()
		if err == nil || cmd.ProcessState.ExitCode() != tc.code {
			t.Fatalf("fsync %d returned %v, want exit %d", tc.attempt, err, tc.code)
		}
		content, err := os.ReadFile(lock)
		if tc.linked {
			if err != nil || string(content) != "complete journal" {
				t.Fatalf("missing recoverable published journal: %q (%v)", content, err)
			}
		} else if !os.IsNotExist(err) {
			t.Fatalf("published journal before first fsync succeeded: %v", err)
		}
	}
}

// Change only the remote publish shell to inject a write failure or uncatchable stop.
type journalFault struct {
	shellFixture
	before, script string
}

func (f journalFault) run(cmd string, data []byte, limit int) ([]byte, error) {
	if bytes.Contains(data, []byte("mode=publish\n")) {
		if !bytes.Contains(data, []byte(f.before)) {
			return nil, fmt.Errorf("missing fault injection point")
		}
		data = bytes.Replace(data, []byte(f.before), []byte(f.script+"\n"+f.before), 1)
	}
	return f.shellFixture.run(cmd, data, limit)
}

func journalInstall(r remoteRunner) error {
	_, err := install(r, bundled, "169.254.76.53", panel{1280, 480}, false, supraLink)
	return err
}

func checkPreparationRemoved(t *testing.T, dir string) {
	t.Helper()
	tx, err := filepath.Glob(filepath.Join(dir, "GaugeDeck-????????????????"))
	if err != nil || len(tx) != 0 {
		t.Fatalf("retained unpublished transaction: %v (%v)", tx, err)
	}
}

func TestInterruptedJournalWriteLeavesPublicLockAbsent(t *testing.T) {
	dir := shellFixtureDir(t)
	fixture := shellFixture{dir: dir}
	// Redirection has already opened the destination when echo fails.
	fault := journalFault{fixture, "journal=$tx", `echo() { case "$1" in SupraLink-v*) return 1;; esac; command echo "$@"; }`}
	if err := journalInstall(fault); err == nil {
		t.Fatal("journal write failure did not interrupt publication")
	}
	if _, err := os.Lstat(filepath.Join(dir, filepath.Base(installLock))); !os.IsNotExist(err) {
		t.Fatalf("partial public journal after failed write: %v", err)
	}
	checkPreparationRemoved(t, dir)
	if err := journalInstall(fixture); err != nil {
		t.Fatal("retry after interrupted journal write", err)
	}
}

func TestPublicationRefusalsDiscardTheirStaging(t *testing.T) {
	for _, cause := range []string{"guard contention", "existing lock", "registration changed"} {
		t.Run(cause, func(t *testing.T) {
			dir := shellFixtureDir(t)
			fixture := interceptInstall{shellFixture{dir: dir}, func(_ string, data []byte) error {
				if !bytes.Contains(data, []byte("mode=publish\n")) {
					return nil
				}
				switch cause {
				case "guard contention":
					proc := exec.Command(hostJournalOps, "guard", filepath.Join(dir, "GaugeDeck-publisher-guard"), "/bin/sh", "-c", "echo ready; read pause")
					hold, err := proc.StdinPipe()
					if err != nil {
						return err
					}
					ready, err := proc.StdoutPipe()
					if err != nil {
						return err
					}
					if err := proc.Start(); err != nil {
						return err
					}
					t.Cleanup(func() { hold.Close(); proc.Wait() })
					if !bufio.NewScanner(ready).Scan() {
						return fmt.Errorf("contender did not acquire guard")
					}
				case "existing lock":
					return os.WriteFile(filepath.Join(dir, filepath.Base(installLock)), []byte("foreign journal"), 0600)
				case "registration changed":
					if err := os.MkdirAll(filepath.Join(dir, "Plugins", "Other"), 0755); err != nil {
						return err
					}
					return os.WriteFile(filepath.Join(dir, "Plugins", "Other", "Other.manifest"), []byte("<plugin/>"), 0644)
				}
				return nil
			}}
			if err := journalInstall(fixture); err == nil {
				t.Fatal("publication accepted refusal")
			}
			checkPreparationRemoved(t, dir)
			if cause == "existing lock" {
				b, err := os.ReadFile(filepath.Join(dir, filepath.Base(installLock)))
				if err != nil || string(b) != "foreign journal" {
					t.Fatal("changed competing journal", err)
				}
			}
		})
	}
}

type failCommitSync struct{ shellFixture }

func (f failCommitSync) run(command string, data []byte, limit int) ([]byte, error) {
	if bytes.Contains(data, []byte("mode=publish\n")) {
		data = bytes.ReplaceAll(data, []byte(`"$journalops"`), []byte("test_journal"))
		stub := `test_journal() {
    if test "$1" = sync && test -f "$tx/committed"; then return 1; fi
    "$journalops" "$@"
}
`
		data = append([]byte(stub), data...)
	}
	return f.shellFixture.run(command, data, limit)
}

func TestCommitSyncFailureRetainsRecoverableJournal(t *testing.T) {
	dir := shellFixtureDir(t)
	fixture := shellFixture{dir: dir}
	if err := journalInstall(failCommitSync{fixture}); err == nil {
		t.Fatal("reported success before syncing commit")
	}
	if _, err := os.Stat(filepath.Join(dir, filepath.Base(installLock))); err != nil {
		t.Fatal("missing recovery journal", err)
	}
	if err := journalInstall(fixture); err != nil {
		t.Fatal("retry after failed commit sync", err)
	}
}

func TestLivePublisherExcludesRecoveryAndReusedPIDDoesNot(t *testing.T) {
	dir := shellFixtureDir(t)
	fixture := shellFixture{dir: dir}
	fifo := filepath.Join(dir, "pause")
	if out, err := exec.Command("mkfifo", fifo).CombinedOutput(); err != nil {
		t.Fatalf("mkfifo: %v %s", err, out)
	}
	ready := filepath.Join(dir, "ready")
	fault := journalFault{fixture, "mkdir -p \"$plugins\"", `echo "$$ ${tx##*/}" > ` + ready + "\nread -r pause < " + fifo}
	done := make(chan error, 1)
	go func() { done <- journalInstall(fault) }()
	deadline := time.Now().Add(10 * time.Second)
	var fields []string
	for time.Now().Before(deadline) {
		data, _ := os.ReadFile(ready)
		fields = strings.Fields(string(data))
		if len(fields) == 2 {
			break
		}
		select {
		case err := <-done:
			t.Fatal("publisher exited before pause", err)
		default:
		}
		time.Sleep(10 * time.Millisecond)
	}
	if len(fields) != 2 {
		t.Fatal("publisher did not pause")
	}
	pid, err := strconv.Atoi(fields[0])
	if err != nil {
		t.Fatal(err)
	}
	publisher, err := os.FindProcess(pid)
	if err != nil {
		t.Fatal(err)
	}
	defer publisher.Kill()
	lock := filepath.Join(dir, filepath.Base(installLock))
	content, err := os.ReadFile(lock)
	if err != nil {
		t.Fatal(err)
	}
	if err := journalInstall(fixture); err == nil || !strings.Contains(err.Error(), "still active") {
		t.Fatal("second installer did not reject the live publisher", err)
	}
	got, err := os.ReadFile(lock)
	if err != nil || !bytes.Equal(got, content) {
		t.Fatal("active journal changed", err)
	}
	if err := publisher.Kill(); err != nil {
		t.Fatal(err)
	}
	if err := <-done; err == nil {
		t.Fatal("publisher survived kill")
	}
	// Simulate a stale PID now assigned to this unrelated, long-lived test process.
	tx := filepath.Join(dir, fields[1])
	old := filepath.Join(tx, "owner-"+fields[0])
	reused := filepath.Join(tx, fmt.Sprintf("owner-%d", os.Getpid()))
	if _, err := os.Stat(old); err == nil {
		if err := os.Rename(old, reused); err != nil {
			t.Fatal(err)
		}
	} else if err := os.Mkdir(reused, 0700); err != nil {
		t.Fatal(err)
	}
	if err := journalInstall(fixture); err != nil {
		t.Fatal("recovery blocked on unrelated reused PID", err)
	}
	if _, err := os.Stat(filepath.Join(tx, "new-SupraLink")); !os.IsNotExist(err) {
		t.Fatal("retained verified payload from a pre-intent interrupted publisher", err)
	}
}
