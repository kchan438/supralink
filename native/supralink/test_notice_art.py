import re
import unittest
from pathlib import Path

import notice_art as art

HERE = Path(__file__).resolve().parent
INSTALLER = HERE.parents[1] / "installer/index.html"

# Masks by number, as in ISO/IEC 18004 (row i, column j).
MASKS = (
    lambda i, j: (i + j) % 2 == 0, lambda i, j: i % 2 == 0, lambda i, j: j % 3 == 0,
    lambda i, j: (i + j) % 3 == 0, lambda i, j: (i // 2 + j // 3) % 2 == 0,
    lambda i, j: i * j % 2 + i * j % 3 == 0, lambda i, j: (i * j % 2 + i * j % 3) % 2 == 0,
    lambda i, j: ((i + j) % 2 + i * j % 3) % 2 == 0,
)


def read_version3(rows):
    """Return the level, mask and text of a version 3 QR matrix in 8-bit mode.

    It reads the symbol back without an encoder: the format information with
    its BCH check, then the single data block in the zigzag order of the
    standard. Version 3 at level M has one block of 44 data codewords.
    """
    size = len(rows)
    dark = lambda i, j: rows[i][j] == "#"
    # Format information beside the top left finder, masked with 0x5412.
    cells = [(i, 8) for i in range(6)] + [(7, 8), (8, 8), (8, 7)] + [(8, 14 - k) for k in range(9, 15)]
    bits = sum(dark(i, j) << k for k, (i, j) in enumerate(cells)) ^ 0x5412
    data = bits >> 10
    remainder = data
    for _ in range(10):
        remainder = (remainder << 1) ^ ((remainder >> 9) * 0x537)
    assert bits & 0x3FF == remainder, "format information fails its BCH check"
    level, mask = "MLHQ"[data >> 3], MASKS[data & 7]
    # Finders with separators and format areas, timing lines, the alignment pattern.
    function = lambda i, j: ((i < 9 and (j < 9 or j >= size - 8)) or (i >= size - 8 and j < 9)
                             or i == 6 or j == 6 or (20 <= i <= 24 and 20 <= j <= 24))
    stream, right = [], size - 1
    while right >= 1:
        if right == 6:
            right = 5
        upward = (right + 1) & 2 == 0
        for vertical in range(size):
            i = size - 1 - vertical if upward else vertical
            for j in (right, right - 1):
                if not function(i, j):
                    stream.append(dark(i, j) ^ mask(i, j))
        right -= 2
    take = lambda start, count: int("".join("1" if b else "0" for b in stream[start:start + count]), 2)
    assert take(0, 4) == 0b0100, "not 8-bit mode"
    length = take(4, 8)
    return level, data & 7, bytes(take(12 + 8 * k, 8) for k in range(length)).decode("ascii")


class NoticeArtTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from PIL import Image
        cls.page = Image.open(HERE / "artwork/page-9.png").convert("RGB")

    def test_backplate_fills_the_page(self):
        self.assertEqual(self.page.size, (art.W, art.H))

    def test_the_installer_names_the_same_page_and_address(self):
        # Both notices send owners to the same place and the same address.
        notice = " ".join(art.text(line) for line in art.LINES)
        installer = INSTALLER.read_text(encoding="utf-8")
        address = re.search(r"[\w.+-]+@[\w-]+(?:\.[\w-]+)+", notice).group(0)
        self.assertEqual(address, "supralinkgithub@gmail.com")
        self.assertTrue(f"mailto:{address}?" in installer, address)
        self.assertIn("github.com/kchan438/supralink", notice)
        self.assertTrue('href="https://github.com/kchan438/supralink"' in installer)

    def test_the_notice_names_how_often_it_appears(self):
        # The text tells owners what free_notice.h does, so neither surprises them.
        shows = int(re.search(r"SHOWS=(\d+)", (HERE / "free_notice.h").read_text(encoding="utf-8")).group(1))
        words = {1: "the first time", 2: "the first two times", 3: "the first three times"}
        notice = " ".join(art.text(line) for line in art.LINES)
        self.assertIn(f"appears {words[shows]} you start the car and open SupraLink", notice)

    def test_qr_code_opens_the_github_page(self):
        self.assertEqual(art.QR_URL, "https://github.com/kchan438/supralink")
        self.assertTrue(f'href="{art.QR_URL}"' in INSTALLER.read_text(encoding="utf-8"))
        self.assertEqual({len(art.QR)} | {len(row) for row in art.QR}, {29})
        level, _, text = read_version3(art.QR)
        self.assertEqual((level, text), ("M", art.QR_URL))

    def test_qr_code_is_drawn_module_for_module(self):
        pixels = self.page.load()
        x0, y0, x1, y1 = art.QR_TILE
        quiet, module = art.QR_QUIET, art.QR_MODULE
        size = len(art.QR) + 2 * quiet
        self.assertEqual((x1 - x0, y1 - y0), (size * module,) * 2)
        for row in range(size):
            for column in range(size):
                inside = quiet <= row < size - quiet and quiet <= column < size - quiet
                expected = inside and art.QR[row - quiet][column - quiet] == "#"
                # Module corners inside the symbol, centres in the rounded quiet zone.
                points = ((1, 1), (1, module - 2), (module - 2, 1), (module - 2, module - 2)) if inside \
                    else ((module // 2, module // 2),)
                for dx, dy in points:
                    x, y = x0 + column * module + dx, y0 + row * module + dy
                    self.assertEqual(pixels[x, y], (0, 0, 0) if expected else art.WHITE, (row, column))

    def test_card_edge_and_got_it_button(self):
        pixels = self.page.load()
        self.assertEqual(pixels[art.CARD[0] + 200, art.CARD[1]], art.AMBER)
        x0, y0, x1, y1 = art.GOT_IT
        self.assertEqual(pixels[x0 + 12, y0 + 6], art.BUTTON)
        # The button's text is white on the button.
        row = [pixels[x, (y0 + y1) // 2] for x in range(x0, x1)]
        self.assertIn(art.WHITE, row)


if __name__ == "__main__":
    unittest.main()
