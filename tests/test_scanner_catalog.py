"""Check the published vehicle survey without requiring the private scan journals."""
from collections import Counter, defaultdict
import csv
import hashlib
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs/diagnostics"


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

        article = (DOCS / "README.md").read_text(encoding="utf8").split("## Standard OBD\n")[1]
        report = (DOCS / "idle-comparison.html").read_text(encoding="utf8")
        self.assertCountEqual(list(requests), re.findall(r"^\| .([0-9A-F]{4,6}). \|", article, re.M))
        rows = re.findall(r"<small>([0-9A-F]{4,6})</small>(.*?)</tr>", report)
        self.assertCountEqual(list(requests), [q for q, _ in rows])
        scans = ["Earlier MOST", "Warm MOST", "Warm HSFZ"]
        counts = [Counter() for _ in scans]
        for q, row in rows:
            replies = re.findall(r"<code>(.*?)</code>", row)
            self.assertEqual(len(replies), 3)
            for i, scan in enumerate(scans):
                fields = requests[q]
                response = fields[0][scan + " response"]
                counts[i][response] += 1
                for field in fields:
                    self.assertEqual(response, field[scan + " response"])
                    raw = field[scan + " hex"]
                    if field[scan + " result"] == "Withheld":
                        self.assertEqual(response, "positive")
                        self.assertFalse(raw or field[scan + " value"])
                        self.assertEqual(replies[i], "Withheld")
                    else:
                        self.assertEqual(replies[i], raw or "No reply", q)
                        if response == "positive":
                            self.assertTrue(raw.startswith(("62" if len(q) == 6 else "41") + q[2:]))
                        else:
                            self.assertEqual(raw, "" if response == "Timeout" else response)
            self.assertEqual(fields[0]["Earlier MOST response"], fields[0]["Warm MOST response"])
            if fields[0]["Warm HSFZ response"] != "Timeout":
                self.assertEqual(fields[0]["Warm HSFZ response"], fields[0]["Warm MOST response"])
        self.assertEqual(counts[0], Counter({"positive": 429, "7F2231": 148, "7F0112": 1}))
        self.assertEqual(counts[2], Counter({"positive": 380, "7F2231": 123, "7F0112": 1, "Timeout": 74}))

    def test_helper_pin(self):
        helper = ROOT / "native/scanner/most-v0.1.2.qnx"
        digest = hashlib.sha256(helper.read_bytes()).hexdigest()
        self.assertIn(digest, (ROOT / "tools/build-scanner.ps1").read_text().lower())
        self.assertIn(digest, (DOCS.parent / "SCANNER.md").read_text(encoding="utf8").lower())


if __name__ == "__main__":
    unittest.main()
