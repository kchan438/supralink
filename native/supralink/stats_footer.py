"""Footers of the six-tab page list that Options > Developers options > Show head unit stats selects.

artwork/footer-{0..4}.png keep the five-tab list. This script moves their
title, idle and selected icons onto the six-tab positions, adds the Head unit
stats tab with its chip icon and writes artwork/footer6-{0..5}.png; the
dashboard shows them as images 52010-52015 (topic_screen.h footerImage).

Usage (Python with Pillow):  python3 stats_footer.py [--fonts DIR]
"""
import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from footer_icons import ICON_TOP, IDLE, SELECTED, WIDTH, _mask
from footer_layout import BUTTON_WIDTH, ICON_SIZE, TAB_ACTIONS, button_left

ART = Path(__file__).with_name("artwork")
HEIGHT = 46
PAGES = len(TAB_ACTIONS)
STATS_TAB = PAGES
TABS = PAGES + 1
TITLE = "Head unit stats"
BAR, RULE = (6, 11, 15, 255), (35, 64, 75, 255)
TITLE_INK, COUNT_INK = (210, 232, 248, 255), (164, 189, 202, 255)
# A tab's tile: the selected tab's rounded highlight with its icon.
TILE = (-16, 2, ICON_SIZE + 16, HEIGHT - 2)
TITLE_RIGHT = 300


def icon_left(tab, count):
    return button_left(tab, count, WIDTH) + (BUTTON_WIDTH - ICON_SIZE) // 2


def tile_box(left):
    return (left + TILE[0], TILE[1], left + TILE[2], TILE[3])


def _chip(d, s):
    """A processor: body, core and three pins on each side."""
    def at(*xy):
        return [v * s for v in xy]
    d.rounded_rectangle(at(7, 7, 21, 21), radius=2 * s, outline=255, width=2 * s)
    d.rectangle(at(11, 11, 17, 17), fill=255)
    for p in (10.5, 14, 17.5):
        for line in ((p, 2.5, p, 6.5), (p, 21.5, p, 25.5), (2.5, p, 6.5, p), (21.5, p, 25.5, p)):
            d.line(at(*line), fill=255, width=round(1.8 * s))


def stats_icon():
    return _mask(_chip, 8)


def draw(fonts):
    old = [Image.open(ART / f"footer-{page}.png").convert("RGBA") for page in range(PAGES)]
    bold = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 19)
    regular = ImageFont.truetype(str(fonts / "segoeui.ttf"), 17)
    written = []
    for page in range(TABS):
        footer = Image.new("RGBA", (WIDTH, HEIGHT), BAR)
        ImageDraw.Draw(footer).line((0, 0, WIDTH - 1, 0), fill=RULE)
        if page < PAGES:
            footer.paste(old[page].crop((0, 1, TITLE_RIGHT, HEIGHT)), (0, 1))
        else:
            # Offsets measured against the Qt-rendered titles of the other pages.
            ImageDraw.Draw(footer).text((5.5, 25), TITLE, font=bold, fill=TITLE_INK, anchor="lm")
        for tab in range(PAGES):
            # The tab as it looks selected on its own page, idle on another.
            source = old[tab] if tab == page else old[(tab + 1) % PAGES]
            tile = source.crop(tile_box(icon_left(tab, PAGES)))
            footer.paste(tile, tile_box(icon_left(tab, TABS))[:2])
        left = icon_left(STATS_TAB, TABS)
        if page == STATS_TAB:
            footer.paste(old[0].crop(tile_box(icon_left(0, PAGES))), tile_box(left)[:2])
            ground = footer.getpixel((left + ICON_SIZE // 2, 7))
        else:
            ground = BAR
        ImageDraw.Draw(footer).rectangle((left - 1, ICON_TOP - 1, left + ICON_SIZE, ICON_TOP + ICON_SIZE), fill=ground)
        glyph = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), SELECTED if page == STATS_TAB else IDLE)
        glyph.putalpha(stats_icon())
        footer.alpha_composite(glyph, (left, ICON_TOP))
        ImageDraw.Draw(footer).text((1164.5, 25), f"{page + 1} / {TABS}", font=regular, fill=COUNT_INK, anchor="rm")
        path = ART / f"footer6-{page}.png"
        footer.save(path)
        written.append(path)
    return written


def main():
    p = argparse.ArgumentParser()
    windows_fonts = (Path("C:/Windows/Fonts"), Path("/mnt/c/Windows/Fonts"))
    p.add_argument("--fonts", type=Path, default=next((d for d in windows_fonts if d.is_dir()), Path(".")),
                   help="directory with segoeuib.ttf and segoeui.ttf")
    args = p.parse_args()
    for path in draw(args.fonts):
        print("wrote:", path)


if __name__ == "__main__":
    main()
