from pathlib import Path
import re
import unittest
import zlib

import trackday_art
import trackday_tokens

HERE = Path(__file__).resolve().parent


class TrackdayArtTest(unittest.TestCase):
    def test_geometry_matches_trackday_screen_header(self):
        header = (HERE / "trackday_screen.h").read_text(encoding="utf-8")
        pairs = (
            ("GCardX", trackday_art.G_CARD_X),
            ("GCardY", trackday_art.G_CARD_Y),
            ("GCardW", trackday_art.G_CARD_W),
            ("GCardH", trackday_art.G_CARD_H),
            ("GCenterX", trackday_art.G_CENTER_X),
            ("GCenterY", trackday_art.G_CENTER_Y),
            ("GRadius", trackday_art.G_RADIUS),
            ("GDividerY", trackday_art.G_DIVIDER_Y),
            ("GReadoutLabelY", trackday_art.G_READOUT_LABEL_Y),
            ("GReadoutValY", trackday_art.G_READOUT_VAL_Y),
            ("GLatX", trackday_art.G_LAT_X),
            ("GLongX", trackday_art.G_LONG_X),
            ("GTotalX", trackday_art.G_TOTAL_X),
            ("VitalCol1X", trackday_art.VITAL_COL1_X),
            ("VitalCol2X", trackday_art.VITAL_COL2_X),
            ("VitalRow1Y", trackday_art.VITAL_ROW1_Y),
            ("VitalRow2Y", trackday_art.VITAL_ROW2_Y),
            ("VitalW", trackday_art.VITAL_W),
            ("VitalH", trackday_art.VITAL_H),
            ("VitalBarDX", trackday_art.VITAL_BAR_DX),
            ("VitalBarDY", trackday_art.VITAL_BAR_DY),
            ("VitalBarW", trackday_art.VITAL_BAR_W),
            ("VitalBarH", trackday_art.VITAL_BAR_H),
            ("VitalHeroDY", trackday_art.VITAL_HERO_DY),
            ("VitalScaleDY", trackday_art.VITAL_SCALE_DY),
            ("VitalCaptionDY", trackday_art.VITAL_CAPTION_DY),
            ("CardRadius", trackday_art.CARD_RADIUS),
        )
        for name, expected in pairs:
            match = re.search(rf"\b{name}\s*=\s*(\d+)\b", header)
            self.assertIsNotNone(match, f"Missing {name} in trackday_screen.h")
            self.assertEqual(int(match.group(1)), expected, name)

        # Exact integer divisions for 1.5 g rings and 40-segment bars (temps 5 F & oil pressure 2.5 PSI).
        self.assertEqual(trackday_art.G_RADIUS % 3, 0)
        self.assertEqual(40 * 7 + 39 * 1, trackday_art.VITAL_BAR_W)
        self.assertEqual(trackday_tokens.load_and_validate()["thresholds"]["oilPressure"]["segmentStepPsi"], 2.5)

    def test_sandboxed_palette_and_backplate_integrity(self):
        tokens = trackday_tokens.load_and_validate()
        pal = trackday_art.build_palette(tokens)
        self.assertEqual(len(pal), 768)

        def rgb_hex(idx):
            r, g, b = pal[3 * idx:3 * idx + 3]
            return f"#{r:02x}{g:02x}{b:02x}"

        # Screen::ink(band, 16) = 145 + 16*band + 15 must match exact token hexes.
        self.assertEqual(rgb_hex(145 + 16 * 0 + 15), tokens["colors"]["muted"].lower())
        self.assertEqual(rgb_hex(145 + 16 * 1 + 15), tokens["colors"]["states"]["cold"].lower())
        self.assertEqual(rgb_hex(145 + 16 * 2 + 15), tokens["colors"]["states"]["operating"].lower())
        self.assertEqual(rgb_hex(145 + 16 * 3 + 15), tokens["colors"]["states"]["warn"].lower())
        self.assertEqual(rgb_hex(145 + 16 * 4 + 15), tokens["colors"]["states"]["critical"].lower())
        self.assertEqual(rgb_hex(145 + 16 * 5 + 15), tokens["colors"]["text"].lower())

        # Committed trackday_atlas.inc inflates cleanly to 1172 x 400 with no transparent 0 pixels.
        atlas = trackday_art.DEFAULT_OUT.read_text(encoding="ascii")
        bg_section = atlas.split("trackdayBackground[]={", 1)[1].split("};", 1)[0]
        compressed = bytes(map(int, re.findall(r"\d+", bg_section)))
        raw = zlib.decompress(compressed)
        self.assertEqual(len(raw), trackday_art.W * trackday_art.H)
        self.assertNotIn(0, raw)


if __name__ == "__main__":
    unittest.main()
