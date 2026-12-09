import json
import re
import unittest
from pathlib import Path

import oil_cooling_art
from topic_art import KEYS

HERE = Path(__file__).resolve().parent


class OilCoolingArtTest(unittest.TestCase):
    def test_layout_matches_generator(self):
        pages = json.loads((HERE / "artwork/layout.json").read_text(encoding="utf-8"))
        self.assertEqual(pages[0], oil_cooling_art.slots())

    def test_slot_kinds_and_keys_are_known_to_the_renderer(self):
        source = (HERE / "topic_screen.h").read_text(encoding="utf-8")
        kinds = re.search(r"enum Operation \{(.*?)\};", source, re.S).group(1)
        known = {k.strip().lower() for k in kinds.split(",")}
        for kind, key, *_ in oil_cooling_art.slots():
            self.assertIn(kind, known)
            self.assertIn(key, KEYS)

    def test_slots_stay_inside_their_cards(self):
        bars = {"rowbar", "marginbar", "thermal"}
        for kind, key, x, y, w, size, low, high in oil_cooling_art.slots():
            card = oil_cooling_art.COOLING if x >= oil_cooling_art.COOLING[0] else oil_cooling_art.OIL
            height = size if kind in bars else size * 80 // 64
            self.assertGreaterEqual(x, card[0] + 20, (kind, key))
            self.assertLessEqual(x + w, card[2] - 20, (kind, key))
            self.assertGreaterEqual(y, card[1] + 70, (kind, key))
            self.assertLessEqual(y + height, card[3] - 8, (kind, key))

    def test_rows_share_one_centre_line(self):
        # Runtime digits fill font rows 12-58 of 64; the caption caps sit on
        # CAPTION_BASE. Caption, value, bar and drive peak of a row are centred
        # within a pixel of each other.
        def digits(y, size):
            return (y + -(-12 * size // 64) + y + (59 * size + 63) // 64 - 1) / 2
        slots = oil_cooling_art.slots()
        for card in (oil_cooling_art.OIL, oil_cooling_art.COOLING):
            for i, (_, key, kind, *_rest) in enumerate(oil_cooling_art.ROWS[card]):
                y = oil_cooling_art.row_top(i)
                by = {s[0]: s for s in slots if s[1] == key and s[2] >= card[0] and s[2] < card[2]}
                bar = by[kind]
                centres = [y + oil_cooling_art.CAPTION_BASE - (oil_cooling_art.CAPTION_CAPS + 1) / 2,
                           digits(by["rowvalue"][3], by["rowvalue"][5]),
                           bar[3] + (bar[5] - 1) / 2,
                           digits(by["drivepeak"][3], by["drivepeak"][5])]
                self.assertLessEqual(max(centres) - min(centres), 1, (key, centres))

    def test_each_reading_keeps_its_place(self):
        # Every reading of the former Oil and Coolant pages: one row with a
        # value, a bar and a drive peak, or a value below the rows.
        slots = oil_cooling_art.slots()
        rows = [(kind, key) for kind, key, *_ in slots if kind in ("rowvalue", "drivepeak")]
        self.assertEqual(len(rows), 16)
        for card in (oil_cooling_art.OIL, oil_cooling_art.COOLING):
            for caption, key, kind, low, high in oil_cooling_art.ROWS[card]:
                self.assertEqual([s[0] for s in slots if s[1] == key and s[0] in ("rowvalue", kind, "drivepeak")],
                                 ["rowvalue", kind, "drivepeak"], key)
        keys = {key for _, key, *_ in slots}
        self.assertEqual(keys, {"OIL_PRESSURE", "OIL_PRESSURE_MIN", "OIL_PRESSURE_MARGIN", "OIL_TEMP", "RPM",
                                "COOLANT_TEMP_F", "RADIATOR_OUTLET_TEMP", "COOLANT_RADIATOR_DELTA",
                                "FAN_REQUEST_PERCENT", "TURBO_PUMP_TARGET_RPM", "TURBO_PUMP_SPEED_RPM",
                                "TURBO_PUMP_CURRENT_AMPS"})


if __name__ == "__main__":
    unittest.main()
