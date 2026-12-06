import unittest

from PIL import Image, ImageChops

import footer_icons
from footer_layout import TAB_ACTIONS


class FooterIconsTest(unittest.TestCase):
    def test_footers_match_generator(self):
        for page in range(len(TAB_ACTIONS)):
            footer = Image.open(footer_icons.ART / f"footer-{page}.png").convert("RGBA")
            redrawn = footer_icons.draw_icons(footer.copy(), page)
            # Pillow versions round antialiased edges slightly differently.
            difference = ImageChops.difference(footer.convert("RGB"), redrawn.convert("RGB"))
            largest = max(high for _, high in difference.getextrema())
            self.assertLessEqual(largest, 8, f"footer-{page}.png: run footer_icons.py")

    def test_own_tab_is_highlighted(self):
        for tab in footer_icons.ICONS:
            left = footer_icons.icon_left(tab)
            for page in range(len(TAB_ACTIONS)):
                footer = Image.open(footer_icons.ART / f"footer-{page}.png").convert("RGB")
                icon = footer.crop((left, footer_icons.ICON_TOP, left + 28, footer_icons.ICON_TOP + 28))
                brightest = max(icon.getpixel((x, y)) for x in range(28) for y in range(28))
                expected = footer_icons.SELECTED if page == tab else footer_icons.IDLE
                self.assertEqual(brightest, expected[:3], (tab, page))


if __name__ == "__main__":
    unittest.main()
