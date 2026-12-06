import json
import re
import unittest
from pathlib import Path

import ignition_art

HERE = Path(__file__).resolve().parent


class IgnitionArtTest(unittest.TestCase):
    def test_layout_matches_generator(self):
        pages = json.loads((HERE / "artwork/layout.json").read_text(encoding="utf-8"))
        self.assertEqual(pages[3], ignition_art.slots())

    def test_slot_kinds_are_drawn_by_the_renderer(self):
        source = (HERE / "topic_screen.h").read_text(encoding="utf-8")
        kinds = re.search(r"enum Operation \{(.*?)\};", source, re.S).group(1)
        known = {k.strip().lower() for k in kinds.split(",")}
        for kind, *_ in ignition_art.slots():
            self.assertIn(kind, known)

    def test_slots_stay_inside_their_cards(self):
        for kind, key, x, y, w, size, low, high in ignition_art.slots():
            card = ignition_art.TIMING if x >= ignition_art.TIMING[0] else ignition_art.TABLE
            self.assertGreaterEqual(x, card[0] + 20, (kind, key))
            self.assertLessEqual(x + w, card[2] - 20, (kind, key))
            self.assertGreaterEqual(y, card[1] + 40, (kind, key))
            self.assertLessEqual(y + size * 80 // 64, card[3] - 8, (kind, key))
            if kind == "zonebar":
                self.assertEqual((low, high), (-ignition_art.BAR_SPAN, ignition_art.BAR_SPAN))
        # One row per cylinder with its four cells, then the six timing values.
        rows = [s for s in ignition_art.slots() if s[1].startswith("IGN_FIRE_ANGLE_CYL_") and s[2] < 800]
        self.assertEqual(len(rows), 24)
        timing = [s[0] for s in ignition_art.slots() if s[2] >= ignition_art.TIMING[0]]
        self.assertEqual(timing, ["median", "spread", "rightvalue", "rightvalue", "rightvalue", "worst"])


if __name__ == "__main__":
    unittest.main()
