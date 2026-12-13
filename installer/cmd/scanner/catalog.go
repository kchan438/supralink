//go:build scanner

package main

import (
	"embed"
	"encoding/hex"
	"fmt"
	"slices"
	"strconv"
	"strings"
)

//go:embed data/*
var assets embed.FS

type field struct {
	Req, Name, Unit       string
	Offset, Width, Length int
	Signed                bool
	Mul, Div, Add         float64
}
type catalog struct {
	Fields   []field
	Requests []string
	CAN      [][]string
}

func (c catalog) first(req string) field {
	for _, f := range c.Fields {
		if f.Req == req {
			return f
		}
	}
	panic("missing field " + req)
}

func loadCatalog() catalog {
	var c catalog
	rows := func(file string) [][]string {
		b, e := assets.ReadFile("data/" + file + ".tsv")
		if e != nil {
			panic("Run tools/build-scanner.ps1 to generate catalog assets")
		}
		var rows [][]string
		for _, line := range strings.Split(strings.TrimSpace(string(b)), "\n") {
			rows = append(rows, strings.Split(line, "\t"))
		}
		return rows
	}
	num := func(x string) float64 {
		v, e := strconv.ParseFloat(x, 64)
		if e != nil {
			panic(e)
		}
		return v
	}
	lengths := map[string]int{}
	c.CAN = rows("can")
	for _, r := range rows("fields") {
		f := field{r[0], r[1], r[2], int(num(r[3])), int(num(r[4])), 0, r[5] == "signed", num(r[6]), num(r[7]), num(r[8])}
		if lengths[f.Req] == 0 {
			c.Requests = append(c.Requests, f.Req)
		}
		lengths[f.Req] = max(lengths[f.Req], f.Offset+f.Width)
		c.Fields = append(c.Fields, f)
	}
	// These service 01 PIDs return bank pairs. Only the first bank is catalogued.
	lengths["0155"], lengths["0156"] = 2, 2
	for i, f := range c.Fields {
		c.Fields[i].Length = lengths[f.Req]
	}
	if len(c.Requests) != 578 || len(c.Fields) != 582 || len(c.CAN) != 33 {
		panic("Incomplete catalog")
	}
	return c
}

// A matching positive reply may contain both useful and unavailable fields.
type requestResult struct {
	status   string
	decoded  bool
	warnings []string
}

func (c catalog) assess(q string, s sample) requestResult {
	if s.Issue != "" {
		return requestResult{status: s.Issue}
	}
	r := requestResult{status: "Positive"}
	for _, f := range c.Fields {
		if f.Req != q {
			continue
		}
		_, status := decode(f, s.Raw)
		switch status {
		case "Decoded":
			r.decoded = true
		case "Check sentinel", "Unexpected length", "Sensor absent":
			if !slices.Contains(r.warnings, status) {
				r.warnings = append(r.warnings, status)
			}
		default:
			return requestResult{status: status}
		}
	}
	return r
}

func (r requestResult) label() string {
	if len(r.warnings) == 0 {
		return r.status
	}
	return r.status + " / " + strings.Join(r.warnings, " / ")
}

func decode(f field, raw string) (float64, string) {
	req, _ := hex.DecodeString(f.Req)
	b, e := hex.DecodeString(raw)
	if e != nil || len(b) == 0 {
		return 0, "Malformed"
	}
	if b[0] == 0x7f {
		if len(b) != 3 || b[1] != req[0] {
			return 0, "Wrong echo"
		}
		if b[2] == 0x78 {
			return 0, "Pending"
		}
		return 0, fmt.Sprintf("NRC %02X", b[2])
	}
	if len(b) < len(req) || b[0] != req[0]+0x40 || string(b[1:len(req)]) != string(req[1:]) {
		return 0, "Wrong echo"
	}
	d := b[len(req):]
	if len(d) != f.Length {
		return 0, "Unexpected length"
	}
	if (f.Req == "0167" || f.Req == "0168") && d[0]&(1<<(f.Offset-1)) == 0 {
		return 0, "Sensor absent"
	}
	var n int64
	for _, x := range d[f.Offset : f.Offset+f.Width] {
		n = n<<8 | int64(x)
	}
	limit := int64(1) << (8 * f.Width)
	// In the parked survey these three DIDs repeatedly returned the same
	// suspect maximum. Other signals use 7FFF as a legitimate midpoint.
	if n == 0x7fff {
		switch f.Req {
		case "224ACC", "224ACD", "2255A5":
			return 0, "Check sentinel"
		case "225572":
			return 0, "Decoded" // 32767 * 0.05 - 1638.35, exactly zero amps
		}
	}
	if n == limit-1 {
		switch f.Req {
		case "225624", "2259FA", "2259FD", "225910", "224306", "2258EA":
		// FF is a numeric value for these signals in the SupraLink decoder.
		default:
			if req[0] == 0x22 || f.Req == "0115" && f.Offset == 1 {
				return 0, "Check sentinel"
			}
		}
	}
	if f.Signed && n >= limit/2 {
		n -= limit
	}
	return float64(n)*f.Mul/f.Div + f.Add, "Decoded"
}
