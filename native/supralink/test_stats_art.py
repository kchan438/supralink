import re
import unittest
from pathlib import Path

import stats_art as art

HERE = Path(__file__).resolve().parent


class StatsArtTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from PIL import Image
        cls.page = Image.open(HERE / "artwork/page-5.png").convert("RGB")

    def test_geometry_matches_renderer(self):
        source = (HERE / "stats_screen.h").read_text(encoding="utf-8")
        block = re.search(r"namespace statspage \{.*?enum \{(.*?)\};", source, re.S).group(1)
        names = dict((name, int(value)) for name, value in re.findall(r"(\w+)=(\d+)", block))
        self.assertEqual(len(names), 23)
        for name, value in names.items():
            self.assertEqual(getattr(art, re.sub(r"(?<!^)(?=[A-Z])", "_", name).upper()), value, name)

    def test_backplate_fills_the_page(self):
        self.assertEqual(self.page.size, (art.W, art.H))

    def assertClear(self, box):
        pixels = self.page.load()
        x0, y0, x1, y1 = box
        for y in range(y0, y1):
            for x in range(x0, x1):
                self.assertEqual(pixels[x, y], art.FILL, (box, x, y))

    def test_runtime_values_land_on_empty_card(self):
        # stats_screen.h draws the values, the bars and the sampling status at
        # runtime: the backplate must leave those areas to the card fill.
        for card, (top, pitch, captions) in art.ROWS.items():
            right = card[2] - art.LABEL_X
            for i, caption in enumerate(captions):
                if card == art.GPU and i:
                    continue
                with self.subTest(card=art.TITLES[card], row=i):
                    y = top + pitch * i
                    self.assertClear((art.VALUE_COLUMN[card], y, right, y + pitch - 6))
        status = art.STATUS_BASE
        self.assertClear((art.VALUE_X, status - 16, art.STATUS_RIGHT, status + 4))

    def test_captions_and_titles_are_printed(self):
        pixels = self.page.load()
        for card, (top, pitch, captions) in art.ROWS.items():
            for i, caption in enumerate(captions):
                if not caption:
                    continue
                y = top + pitch * i
                inked = [pixels[x, yy] for x in range(card[0] + art.LABEL_X, art.VALUE_COLUMN[card])
                         for yy in range(y + 4, y + art.CAPTION_BASE + 2)]
                self.assertTrue(any(sum(p) > 300 for p in inked), caption)


if __name__ == "__main__":
    unittest.main()
