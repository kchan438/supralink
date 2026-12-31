import copy
import json
from pathlib import Path
import tempfile
import unittest

import trackday_tokens


class TrackdayTokensTest(unittest.TestCase):
    def test_committed_inc_matches_generator_and_passes_contrast(self):
        tokens = trackday_tokens.load_and_validate()
        generated = trackday_tokens.render_inc(tokens)
        committed = trackday_tokens.DEFAULT_OUT.read_text(encoding="ascii")
        self.assertEqual(committed, generated)

    def test_locked_palette_and_terminology_invariants(self):
        raw = trackday_tokens.DEFAULT_TOKENS.read_text(encoding="utf-8")
        for forbidden in ("Caut", "°KW", "^KW"):
            self.assertNotIn(forbidden, raw)
        tokens = json.loads(raw)
        states = tokens["colors"]["states"]
        self.assertEqual(states["cold"].lower(), "#37cafa")
        self.assertEqual(states["operating"].lower(), "#4ec496")
        self.assertEqual(states["warn"].lower(), "#ffbd4a")
        self.assertEqual(states["critical"].lower(), "#ff808c")
        self.assertEqual(states["staleOrUnavailable"].lower(), "#b4c5cc")
        self.assertTrue(tokens["display"]["heroDigitsAlwaysWhite"])
        self.assertEqual(tokens["display"]["horizontalBarCornerRadiusPx"], 0)
        self.assertEqual(tokens["display"]["solidBarMinFillPx"], 2)
        self.assertEqual(tokens["display"]["minFontPx"], 19)
        self.assertEqual(tokens["display"]["minCapHeightBodyPx"], 14)
        self.assertEqual(tokens["display"]["alertBorderPx"], 4)
        self.assertEqual(
            tokens["display"]["defaults"],
            {
                "gaugeStyle": "solid",
                "scaleLabels": "major",
                "gLayout": "rings",
                "tracerStyle": "slice",
                "persistenceSec": 5,
            },
        )
        self.assertEqual(tokens["thresholds"]["gMeter"]["defaultPersistenceSec"], 5)
        oilp = tokens["thresholds"]["oilPressure"]
        self.assertEqual(oilp["staticCriticalPsi"], 35)
        self.assertEqual(oilp["staticWarnPsi"], 45)
        self.assertEqual(oilp["idleGateRpm"], 2000)
        self.assertEqual(oilp["idleStateColor"].lower(), "#b4c5cc")
        self.assertEqual(oilp["segmentStepPsi"], 2.5)
        self.assertEqual(oilp["scaleBar"], [0, 7])
        self.assertEqual(tokens["thresholds"]["fluids"]["scaleC"], [40, 160])
        self.assertEqual(
            tokens["alertPolicy"]["hysteresis"],
            {"tempClearDeltaF": 5, "oilPressureClearDeltaPsi": 3, "minPersistMs": 500},
        )

    def test_validator_rejects_amber_stale_or_low_contrast(self):
        base = json.loads(trackday_tokens.DEFAULT_TOKENS.read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as tmp:
            bad_stale = copy.deepcopy(base)
            bad_stale["colors"]["states"]["staleOrUnavailable"] = "#ffbd4a"
            p1 = Path(tmp) / "bad_stale.json"
            p1.write_text(json.dumps(bad_stale), encoding="utf-8")
            with self.assertRaises(ValueError):
                trackday_tokens.load_and_validate(p1)

            low_contrast = copy.deepcopy(base)
            low_contrast["colors"]["states"]["warn"] = "#554411"
            p2 = Path(tmp) / "low_contrast.json"
            p2.write_text(json.dumps(low_contrast), encoding="utf-8")
            with self.assertRaises(ValueError):
                trackday_tokens.load_and_validate(p2)


if __name__ == "__main__":
    unittest.main()
