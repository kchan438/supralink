"""Check the published vehicle survey without requiring the private scan journals."""
from collections import Counter, defaultdict
import csv
import hashlib
from html import escape
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs/diagnostics"


# Keep an explicit redaction list so changing all three reports cannot expose a field.
PRIVATE = set("""
    0121 0130 0131 224403 224404 224411 224412 2248D0 224A00 225489 22550E
    22558E 22558F 225784 2257A4 2257E3 22583D 2258A7 2259A2 2259A3 2259B3 2259B6
""".split())


def display(field, scan):
    result = field[scan + " result"]
    if result != "Decoded":
        return result
    unit = field["Unit"]
    unit = {"1/min": "RPM", "1/minutes": "RPM", "-": ""}.get(unit, unit)
    number = f"{float(field[scan + ' value']):.6f}".rstrip("0").rstrip(".")
    return escape(f"{number} {unit}".strip())


class ScannerCatalog(unittest.TestCase):
    def test_reports(self):
        with (DOCS / "idle-comparison.csv").open(encoding="utf-8-sig") as f:
            fields = list(csv.DictReader(f))
        self.assertEqual(len(fields), 582)
        requests = defaultdict(list)
        for field in fields:
            requests[field["Request"]].append(field)
        self.assertEqual(len(requests), 578)
        self.assertEqual(sum(q.startswith("22") for q in requests), 543)

        intro, article = (DOCS / "README.md").read_text(encoding="utf8").split("## Standard OBD\n", 1)
        report = (DOCS / "idle-comparison.html").read_text(encoding="utf8")
        self.assertCountEqual(list(requests), re.findall(r"^\| .([0-9A-F]{4,6}). \|", article, re.M))
        markdown = {line.split("|")[1].strip(" `"): line for line in article.splitlines()
                    if line.startswith("| `")}
        rows = re.findall(r"<small>([0-9A-F]{4,6})</small>(.*?)</tr>", report)
        self.assertCountEqual(list(requests), [q for q, _ in rows])
        scans = ["Earlier MOST", "Warm MOST", "Warm HSFZ"]
        counts = [Counter() for _ in scans]
        for q, row in rows:
            fields = requests[q]
            names = "<br>".join(escape(f["Measurement"]) for f in fields)
            self.assertTrue(row.startswith(f"</td><td>{names}</td>"), q)
            cells = re.findall(r'<td class="[^"]+">(.*?)<small>([0-9]+) ms</small>', row)
            self.assertEqual(len(cells), 3, q)
            visible = []
            replies = re.findall(r"<code>(.*?)</code>", row)
            self.assertEqual(len(replies), 3)
            for i, scan in enumerate(scans):
                response = fields[0][scan + " response"]
                shown = fields if response == "positive" else fields[:1]
                expected = "<br>".join(display(f, scan) for f in shown)
                visible.append(expected)
                self.assertEqual(cells[i], (expected, fields[0][scan + " ms"]), (q, scan))
                counts[i][response] += 1
                for field in fields:
                    self.assertEqual(response, field[scan + " response"])
                    raw = field[scan + " hex"]
                    result = field[scan + " result"]
                    self.assertEqual(bool(field[scan + " value"]), result == "Decoded", (q, scan))
                    self.assertEqual(result == "Withheld", q in PRIVATE and response == "positive", (q, scan))
                    if q in {"224ACC", "224ACD", "2255A5"} and raw.endswith("7FFF"):
                        self.assertEqual(result, "Check sentinel")
                    if result == "Withheld":
                        self.assertEqual(response, "positive")
                        self.assertFalse(raw or field[scan + " value"])
                        self.assertEqual(replies[i], "Withheld")
                    else:
                        self.assertEqual(replies[i], raw or "No reply", q)
                        if response == "positive":
                            self.assertTrue(raw.startswith(("62" if len(q) == 6 else "41") + q[2:]))
                        else:
                            self.assertEqual(raw, "" if response == "Timeout" else response)
            self.assertEqual(markdown[q], f"| `{q}` | {names} | " + " | ".join(visible) + " |")
            self.assertEqual(fields[0]["Earlier MOST response"], fields[0]["Warm MOST response"])
            if fields[0]["Warm HSFZ response"] != "Timeout":
                self.assertEqual(fields[0]["Warm HSFZ response"], fields[0]["Warm MOST response"])
        for scan, label in zip(scans, ["Earlier MOST", "Warm idle MOST", "Warm idle HSFZ"]):
            # Every withheld positive in this survey was a decoded field.
            decoded = sum(f[scan + " result"] in {"Decoded", "Withheld"}
                          for group in requests.values() for f in group)
            outcomes = Counter(group[0][scan + " response"] for group in requests.values())
            negative = outcomes["7F2231"] + outcomes["7F0112"]
            self.assertIn(f'| {label} | {outcomes["positive"]} | {negative} | '
                          f'{outcomes["Timeout"]} | {decoded} |', intro)
        self.assertEqual(counts[0], Counter({"positive": 429, "7F2231": 148, "7F0112": 1}))
        self.assertEqual(counts[2], Counter({"positive": 380, "7F2231": 123, "7F0112": 1, "Timeout": 74}))

    def test_helper_pin(self):
        helper = ROOT / "native/scanner/most-v0.1.2.qnx"
        digest = hashlib.sha256(helper.read_bytes()).hexdigest()
        self.assertIn(digest, (ROOT / "tools/build-scanner.ps1").read_text().lower())
        self.assertIn(digest, (DOCS.parent / "SCANNER.md").read_text(encoding="utf8").lower())


if __name__ == "__main__":
    unittest.main()
