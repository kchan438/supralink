//go:build scanner

package main

import (
	"archive/zip"
	"encoding/xml"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"time"
)

type sheet struct {
	name   string
	widths []int
	rows   [][]any
}

func (s *sheet) row(values ...any) { s.rows = append(s.rows, values) }
func export(path, source string, start time.Time, c catalog, samples map[string]sample, stop error) error {
	summary := sheet{name: "Summary", widths: []int{31, 99}}
	std := sheet{name: "Standard OBD", widths: []int{14, 54, 24, 16, 16, 13, 32, 10, 11, 12, 13, 13, 14, 14, 30}}
	enhanced := sheet{name: "B58", widths: std.widths}
	working := sheet{name: "Decoded", widths: std.widths}
	can := sheet{name: "PT-CAN reference", widths: []int{13, 40, 15, 11, 12, 12, 14, 14, 14, 28}}
	raw := sheet{name: "Raw replies", widths: []int{16, 30, 14, 12, 13, 23, 70}}
	for _, s := range []*sheet{&std, &enhanced, &working} {
		s.row("Request", "Measurement", "Result", "Value", "Unit", "Time (ms)", "Raw reply", "Offset", "Bytes", "Signed", "Multiply", "Divide", "Add", "Source", "UTC")
	}
	can.row("CAN ID", "Signal", "Unit", "Offset", "Length", "Bit mode", "Multiply", "Divide", "Add", "Coverage")
	for _, r := range c.CAN {
		can.row(r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], "Reference only")
	}
	raw.row("Source", "UTC", "ECU", "Request", "Time (ms)", "Result", "Reply hex")
	counts := map[string]int{}
	for _, q := range c.Requests {
		s, ok := samples[q]
		if !ok {
			continue
		}
		result := c.assess(q, s)
		bucket := result.status
		if bucket == "Positive" {
			bucket = "Positive replies"
		} else if strings.HasPrefix(bucket, "NRC ") {
			bucket = "Negative reply"
		}
		counts[bucket]++
		raw.row(source, s.At, "DME 0x12", q, s.MS, result.label(), s.Raw)
	}
	warnings := map[string]int{}
	for _, f := range c.Fields {
		s, ok := samples[f.Req]
		v, status := decode(f, s.Raw)
		var ms, value any
		if !ok {
			status = "Not queried"
		} else {
			ms = s.MS
			if s.Issue != "" {
				status = s.Issue
			}
		}
		if status == "Decoded" {
			value = v
		} else if ok && s.Issue == "" {
			warnings[status]++
		}
		row := []any{f.Req, f.Name, status, value, f.Unit, ms, s.Raw, f.Offset, f.Width, fmt.Sprint(f.Signed), f.Mul, f.Div, f.Add, source, s.At}
		if len(f.Req) == 4 {
			std.row(row...)
		} else {
			enhanced.row(row...)
		}
		if value != nil {
			working.row(row...)
		}
	}
	summary.row("SUPRALINK", "B58   /   Diagnostic survey")
	summary.row("Source", source)
	if source == "SIMULATED" {
		summary.row("Offline demonstration", "Synthetic responses only. No vehicle measurements.")
	}
	summary.row("Started", start.Format(time.RFC3339))
	if stop == nil {
		summary.row("Survey", "Complete")
	} else {
		summary.row("Stopped early", stop.Error())
	}
	summary.row("Attempted requests", len(samples))
	summary.row("Unqueried requests", len(c.Requests)-len(samples))
	summary.row("Decoded measurements", len(working.rows)-1)
	for _, key := range []string{"Unexpected length", "Check sentinel", "Sensor absent"} {
		if warnings[key] > 0 {
			summary.row(key+" (measurements)", warnings[key])
		}
	}
	for _, key := range []string{"Positive replies", "Negative reply", "Timeout", "Route refused", "Link error", "Wrong echo", "Pending", "Malformed"} {
		if counts[key] > 0 {
			summary.row(key+" (requests)", counts[key])
		}
	}
	summary.row("Interpretation", "Decoded values use reference formulas. Confirm units, sensor availability and scaling separately.")
	summary.row("Missing data", "A timeout or route refusal does not establish ECU support. Review raw replies for sentinels.")
	summary.row("Formula", "Big-endian raw × Multiply ÷ Divide + Add. Offsets start after the echoed PID or DID.")
	summary.row("Coverage", "35 standard PIDs and 543 B58 DIDs. PT-CAN signals require a separate passive capture.")
	summary.row("Catalog", "The SECRET Ingredient!  •  G29/J29 and B58 tables")
	for _, route := range []string{"dme/b58", "obd/g29", "can/g29"} {
		summary.row("Reference", "https://thesecretingredient.neocities.org/bmw/"+route+"/")
	}
	return workbook(path, []sheet{summary, working, enhanced, std, raw, can})
}

// Minimal OOXML with inline strings. Vehicle data is never interpreted as a formula.
func workbook(path string, sheets []sheet) error {
	file, e := os.CreateTemp(filepath.Dir(path), ".survey-*.tmp")
	if e != nil {
		return e
	}
	defer os.Remove(file.Name())
	defer file.Close()
	z := zip.NewWriter(file)
	put := func(name, s string) {
		if e != nil {
			return
		}
		w, err := z.Create(name)
		if err != nil {
			e = err
			return
		}
		_, e = fmt.Fprint(w, s)
	}
	const ns = "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
	const rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
	const rels = "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
	put("_rels/.rels", rels+"<Relationship Id=\"rId1\" Type=\""+rel+"/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>")
	types := `<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/><Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>`
	book := `<workbook xmlns="` + ns + `" xmlns:r="` + rel + `"><sheets>`
	links := rels + `<Relationship Id="style" Type="` + rel + `/styles" Target="styles.xml"/>`
	style := `<styleSheet xmlns="` + ns + `"><fonts count="2"><font><sz val="11"/><name val="Calibri"/></font><font><b/><color rgb="FFFFFFFF"/><sz val="11"/><name val="Calibri"/></font></fonts><fills count="6"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/></fill>`
	for _, color := range []string{"122943", "D9F4E7", "FFE2DD", "FFF0CC"} {
		style += `<fill><patternFill patternType="solid"><fgColor rgb="FF` + color + `"/><bgColor indexed="64"/></patternFill></fill>`
	}
	style += `</fills><borders count="1"><border/></borders><cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs><cellXfs count="5"><xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>`
	for k := 1; k <= 4; k++ {
		font := 0
		if k == 1 {
			font = 1
		}
		style += fmt.Sprintf(`<xf numFmtId="0" fontId="%d" fillId="%d" borderId="0" xfId="0" applyFill="1" applyFont="1"/>`, font, k+1)
	}
	put("xl/styles.xml", style+`</cellXfs><cellStyles count="1"><cellStyle name="Normal" xfId="0" builtinId="0"/></cellStyles></styleSheet>`)
	for idx, s := range sheets {
		id := idx + 1
		name := fmt.Sprintf("worksheets/sheet%d.xml", id)
		types += `<Override PartName="/xl/` + name + `" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>`
		links += fmt.Sprintf(`<Relationship Id="rId%d" Type="%s/worksheet" Target="%s"/>`, id, rel, name)
		book += fmt.Sprintf(`<sheet name="%s" sheetId="%d" r:id="rId%d"/>`, s.name, id, id)
		var b strings.Builder
		b.WriteString(`<worksheet xmlns="` + ns + `"><sheetViews><sheetView workbookViewId="0"><pane ySplit="1" topLeftCell="A2" activePane="bottomLeft" state="frozen"/></sheetView></sheetViews><cols>`)
		for i, width := range s.widths {
			fmt.Fprintf(&b, `<col min="%d" max="%d" width="%d" customWidth="1"/>`, i+1, i+1, width)
		}
		b.WriteString("</cols><sheetData>")
		for i, row := range s.rows {
			fmt.Fprintf(&b, `<row r="%d" ht="20" customHeight="1">`, i+1)
			for j, v := range row {
				if v == nil {
					continue
				}
				style := 0
				if i == 0 {
					style = 1
				} else if x, ok := v.(string); ok {
					switch {
					case x == "Decoded" || x == "Positive":
						style = 2
					case strings.HasPrefix(x, "NRC ") || x == "Link error":
						style = 3
					case strings.HasPrefix(x, "Positive / ") || x == "Unexpected length" || x == "Sensor absent" || x == "SIMULATED" || x == "Timeout" || x == "Check sentinel" || x == "Route refused":
						style = 4
					}
				}
				fmt.Fprintf(&b, `<c r="%c%d" s="%d"`, 'A'+j, i+1, style)
				if x, ok := v.(string); ok {
					b.WriteString(` t="inlineStr"><is><t>`)
					xml.EscapeText(&b, []byte(x))
					b.WriteString("</t></is></c>")
				} else {
					fmt.Fprintf(&b, "><v>%v</v></c>", v)
				}
			}
			b.WriteString("</row>")
		}
		b.WriteString("</sheetData>")
		if idx != 0 {
			fmt.Fprintf(&b, `<autoFilter ref="A1:%c%d"/>`, 'A'+len(s.widths)-1, len(s.rows))
		}
		b.WriteString("</worksheet>")
		put("xl/"+name, b.String())
	}
	put("xl/workbook.xml", book+"</sheets></workbook>")
	put("xl/_rels/workbook.xml.rels", links+"</Relationships>")
	put("[Content_Types].xml", types+"</Types>")
	if e != nil {
		return e
	}
	if e = z.Close(); e != nil {
		return e
	}
	if e = file.Close(); e != nil {
		return e
	}
	return os.Rename(file.Name(), path)
}
