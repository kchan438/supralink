package main

import (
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
	if err := journalInstall(fixture); err != nil {
		t.Fatal("retry after interrupted journal write", err)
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
}
