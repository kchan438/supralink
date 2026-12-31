import unittest
from pathlib import Path
from zipfile import ZipFile

from PIL import Image

import stats_footer as footer
from footer_icons import IDLE, SELECTED
from footer_layout import ICON_SIZE
from stats_menu import FOOTER_IMAGES

PAYLOAD = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink"


class StatsFooterTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.five = [Image.open(footer.ART / f"footer-{p}.png").convert("RGBA") for p in range(footer.PAGES)]
        cls.six = [Image.open(footer.ART / f"footer6-{p}.png").convert("RGBA") for p in range(footer.TABS)]

    def test_one_footer_per_tab(self):
        self.assertEqual(footer.TABS, 7)
        for image in self.six:
            self.assertEqual(image.size, self.five[0].size)

    def test_page_titles_carry_over(self):
        box = (0, 1, footer.TITLE_RIGHT, footer.HEIGHT)
        for page in range(footer.PAGES):
            self.assertEqual(self.six[page].crop(box).tobytes(), self.five[page].crop(box).tobytes(), page)

    def test_tabs_move_unchanged_to_six_positions(self):
        for page in range(footer.TABS):
            for tab in range(footer.PAGES):
                with self.subTest(page=page, tab=tab):
                    source = self.five[tab] if tab == page else self.five[(tab + 1) % footer.PAGES]
                    old = source.crop(footer.tile_box(footer.icon_left(tab, footer.PAGES)))
                    new = self.six[page].crop(footer.tile_box(footer.icon_left(tab, footer.TABS)))
                    self.assertEqual(new.tobytes(), old.tobytes())

    def test_stats_icon_is_highlighted_on_its_page_only(self):
        left, top = footer.icon_left(footer.STATS_TAB, footer.TABS), footer.ICON_TOP
        for page in range(footer.TABS):
            icon = self.six[page].convert("RGB").crop((left, top, left + ICON_SIZE, top + ICON_SIZE))
            brightest = max(icon.getpixel((x, y)) for x in range(ICON_SIZE) for y in range(ICON_SIZE))
            expected = SELECTED if page == footer.STATS_TAB else IDLE
            self.assertEqual(brightest, expected[:3], page)

    def test_archive_holds_the_artwork(self):
        with ZipFile(PAYLOAD / "SupraLink_ALL_Images.zip") as images:
            for page in range(footer.TABS):
                data = (footer.ART / f"footer6-{page}.png").read_bytes()
                self.assertEqual(images.read(f"{FOOTER_IMAGES + page}.png"), data, page)
            # 52000 + 10 * list + slot, list 1 Head unit stats, 2 MHD+, 3 both (page_list.h).
            self.assertEqual([(first - 52000) // 10 for _, first, _ in footer.SETS], [1, 2, 3])
            for stem, first, extras in footer.SETS:
                for slot in range(footer.PAGES + len(extras)):
                    data = (footer.ART / f"{stem}-{slot}.png").read_bytes()
                    self.assertEqual(images.read(f"{first + slot}.png"), data, (stem, slot))

    def test_mhd_lists_carry_the_dashboard_tabs_and_their_own(self):
        for stem, _, extras in footer.SETS[1:]:
            tabs = footer.PAGES + len(extras)
            images = [Image.open(footer.ART / f"{stem}-{p}.png").convert("RGBA") for p in range(tabs)]
            for page, image in enumerate(images):
                self.assertEqual(image.size, self.five[0].size)
                self.assertEqual(image.getpixel((8, 5)), footer.BAR)
                self.assertEqual(image.getpixel((1100, 8)), footer.BAR)
                for tab in range(footer.PAGES):
                    source = self.five[tab] if tab == page else self.five[(tab + 1) % footer.PAGES]
                    old = source.crop(footer.tile_box(footer.icon_left(tab, footer.PAGES)))
                    new = image.crop(footer.tile_box(footer.icon_left(tab, tabs)))
                    self.assertEqual(new.tobytes(), old.tobytes(), (stem, page, tab))
                for slot in range(footer.PAGES, tabs):
                    left, top = footer.icon_left(slot, tabs), footer.ICON_TOP
                    icon = image.convert("RGB").crop((left, top, left + ICON_SIZE, top + ICON_SIZE))
                    brightest = max(icon.getpixel((x, y)) for x in range(ICON_SIZE) for y in range(ICON_SIZE))
                    self.assertEqual(brightest, (SELECTED if page == slot else IDLE)[:3], (stem, page, slot))

    def test_mhd_and_stats_icons_differ(self):
        self.assertNotEqual(footer.mhd_icon().tobytes(), footer.stats_icon().tobytes())


if __name__ == "__main__":
    unittest.main()
