import re
import unittest
from pathlib import Path

import g_meter_art as art

HERE = Path(__file__).resolve().parent


class GMeterArtTest(unittest.TestCase):
    def test_geometry_matches_renderer(self):
        source = (HERE / "g_meter_screen.h").read_text(encoding="utf-8")
        block = re.search(r"namespace meter \{.*?enum \{(.*?)\};", source, re.S).group(1)
        names = dict((name, int(value)) for name, value in re.findall(r"(\w+)=(\d+)", block))
        self.assertEqual(len(names), 19)
        for name, value in names.items():
            self.assertEqual(getattr(art, re.sub(r"(?<!^)(?=[A-Z])", "_", name).upper()), value, name)

    def test_only_the_disc_has_the_tinted_band_colours(self):
        # The renderer tints exactly these colours inside the reach area: the
        # rings, the axes and everything outside the 1.5 g circle must differ.
        from PIL import Image
        im = Image.open(HERE / "artwork/page-4.png").convert("RGB")
        bands = {rgb for _, rgb in art.BANDS}
        pixels = im.load()
        for y in range(art.H):
            for x in range(art.W):
                if pixels[x, y] in bands:
                    self.assertLessEqual((x - art.CENTER_X) ** 2 + (y - art.CENTER_Y) ** 2,
                                         (art.RADIUS + 1) ** 2, (x, y))
        for g, rgb in art.BANDS:   # each band just inside its outer ring, on a diagonal
            r = art.ring(g) - 6
            self.assertEqual(pixels[round(art.CENTER_X + r * .6), round(art.CENTER_Y + r * .8)], rgb, g)
        for offset in (20, 60, 120):   # the axes stay visible on top of the area
            self.assertNotIn(pixels[art.CENTER_X + offset, art.CENTER_Y], bands)
            self.assertNotIn(pixels[art.CENTER_X, art.CENTER_Y - offset], bands)
        for g in (.5, 1.0, 1.5):       # and the rings
            self.assertNotIn(pixels[art.CENTER_X, round(art.CENTER_Y + art.ring(g))], bands, g)


if __name__ == "__main__":
    unittest.main()
