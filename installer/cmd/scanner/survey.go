//go:build scanner

package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/signal"
	"path/filepath"
	"slices"
	"strings"
	"time"
)

type sample struct {
	Request, Raw, Issue string
	MS                  int64
	At                  string
}
type reader func(string) (sample, error)

var errNotSent = errors.New("request not sent")

func demoRead(q string) (sample, error) {
	raw := map[string]string{"224807": "6248071388", "224205": "62420531FB", "010C": "410C1AF8", "0105": "41055E", "224A49": "624A49FFE8", "225910": "62591000", "2258ED": "6258EDFF", "0167": "4167036061", "010D": "410D00", "0142": "414236B0", "224300": "6243000E24"}[q]
	if q == "224306" {
		return sample{Issue: "Timeout", MS: 2000}, nil
	}
	if q == "2258EA" {
		return sample{Issue: "Route refused", MS: 28}, nil
	}
	if raw == "" {
		raw = "7F" + q[:2] + "31"
	}
	return sample{Raw: raw, MS: 24}, nil
}

func survey(dir, source string, read reader) (string, error) {
	cancel := make(chan os.Signal, 1)
	signal.Notify(cancel, os.Interrupt)
	defer signal.Stop(cancel)
	c := loadCatalog()
	if err := os.MkdirAll(dir, 0700); err != nil {
		return "", err
	}
	start := time.Now()
	base := filepath.Join(dir, "SupraLink-"+source+"-"+start.Format("20060102-150405.000"))
	f, err := os.OpenFile(base+".jsonl", os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return "", err
	}
	enc := json.NewEncoder(f)
	samples := map[string]sample{}
	order := []string{"224807"}
	// MOST registration only proves that the head unit can see the tunnel.
	// Keep two other known DME reads at the front in case RPM times out.
	if source == "MOST" {
		order = append(order, "224205", "224300")
	}
	checks := len(order)
	// Check the DME first, then the remaining enhanced reads before the OBD group.
	for _, service := range []string{"22", "01"} {
		for _, q := range c.Requests {
			if !slices.Contains(order[:checks], q) && strings.HasPrefix(q, service) {
				order = append(order, q)
			}
		}
	}
	issues, received := 0, 0
	var stop error
scan:
	for i, q := range order {
		if i > 0 && source != "SIMULATED" {
			time.Sleep(150 * time.Millisecond)
		}
		select {
		case <-cancel:
			stop = errors.New("cancelled by operator")
			break scan
		default:
		}
		s, e := read(q)
		if errors.Is(e, errNotSent) {
			stop = e
			break
		}
		s.Request = q
		s.At = time.Now().UTC().Format(time.RFC3339Nano)
		if e != nil {
			s.Issue = "Link error"
			stop = e
		}
		samples[q] = s
		if e := enc.Encode(struct {
			Source string
			sample
		}{source, s}); e != nil {
			stop = e
			break
		}
		if i%20 == 0 {
			if e := f.Sync(); e != nil {
				stop = e
				break
			}
		}
		if s.Issue != "" {
			issues++
		} else {
			issues = 0
		}
		result := c.assess(q, s)
		status := result.label()
		if source == "MOST" && received == 0 {
			fmt.Printf("  DME %s    %s    %d ms\n", q, status, s.MS)
		}
		if result.decoded {
			received++
		}
		if received > 0 && (source != "SIMULATED" || i%100 == 0 || i == len(order)-1) {
			fmt.Printf("\r  %3d / %d    %-6s   %3d decoded requests    ", i+1, len(order), q, received)
		}
		if stop != nil {
			break
		}
		if received == 0 {
			if status == "Timeout" && i+1 < checks {
				continue
			}
			if status == "Timeout" {
				stop = fmt.Errorf("no matching DME reply on %s after %d checks (last timeout %d ms). Confirm full ignition is on. iDrive can wake separately", source, i+1, s.MS)
			} else {
				stop = fmt.Errorf("DME check %s failed (%s, %d ms). No further requests sent", q, status, s.MS)
			}
			break
		}
		if issues >= 5 {
			stop = errors.New("five consecutive transport failures. Check the connection")
			break
		}
	}
	fmt.Println()
	stop = errors.Join(stop, f.Close())
	path := base + ".xlsx"
	if stop != nil {
		path = base + "-partial.xlsx"
	}
	if err := export(path, source, start, c, samples, stop); err != nil {
		return base + ".jsonl", errors.Join(stop, err)
	}
	return path, stop
}
