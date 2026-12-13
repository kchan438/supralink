"""Footers of the page lists with optional pages (page_list.h).

artwork/footer-{0..4}.png keep the five-tab list. This script moves their
title, idle and selected icons onto the positions of a longer list and adds
the optional tabs: MHD+ with its map selector, which the installer turns on,
and Head unit stats with its chip, which Options > Developers options > Show
head unit stats selects. It writes artwork/footer6-{0..5}.png (Head unit
stats, images 52010-52015), footer6m-{0..5}.png (MHD+, 52020-52025) and
footer7-{0..6}.png (both, 52030-52036); topic_screen.h footerImage picks one.
Bootmod3 shares the MHD+ tab and icon; footer6b-5.png (52040) and
footer7b-5.png (52041) give its own page the title Bootmod3. MG Flasher does
the same with footer6g-5.png (52042) and footer7g-5.png (52043).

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


def mhd_icon():
    """A map selector: a knob with its pointer and four detents, one per map."""
    def selector(d, s):
        def at(*xy):
            return [v * s for v in xy]
        d.ellipse(at(4.5, 7, 23.5, 26), outline=255, width=2 * s)
        d.line(at(14, 16.5, 9.4, 13.2), fill=255, width=round(2.4 * s))
        for x, y, u, v in ((2.6, 8.6, 4.8, 10.1), (10.4, 2.4, 11.1, 4.9), (17.6, 2.4, 16.9, 4.9), (25.4, 8.6, 23.2, 10.1)):
            d.line(at(x, y, u, v), fill=255, width=2 * s)
    return _mask(selector, 8)


# The optional pages, in page order (page_list.h): title and icon.
EXTRAS = {"mhd": ("MHD+", mhd_icon), "stats": (TITLE, stats_icon)}
# The footer sets beside footer-{0..4}: file stem, first image (52000+10*list)
# and the optional pages the list holds.
SETS = (("footer6", 52010, ("stats",)), ("footer6m", 52020, ("mhd",)), ("footer7", 52030, ("mhd", "stats")))
# Bootmod3 on the MHD+ tab (tuning_option.h): only the title of the tuning
# page's own image differs. File stem, image (page_list.h BM3_FOOTER) and list.
BM3_TITLE = "Bootmod3"
BM3_SETS = (("footer6b", 52040, ("mhd",)), ("footer7b", 52041, ("mhd", "stats")))
# MG Flasher on the MHD+ tab, likewise (page_list.h MG_FOOTER).
MG_TITLE = "MG Flasher"
MG_SETS = (("footer6g", 52042, ("mhd",)), ("footer7g", 52043, ("mhd", "stats")))


def draw_set(old, fonts, stem, extras, titles=None, pages=None):
    bold = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 19)
    regular = ImageFont.truetype(str(fonts / "segoeui.ttf"), 17)
    tabs = PAGES + len(extras)
    written = []
    for page in range(tabs) if pages is None else pages:
        footer = Image.new("RGBA", (WIDTH, HEIGHT), BAR)
        ImageDraw.Draw(footer).line((0, 0, WIDTH - 1, 0), fill=RULE)
        if page < PAGES:
            footer.paste(old[page].crop((0, 1, TITLE_RIGHT, HEIGHT)), (0, 1))
        else:
            # Offsets measured against the Qt-rendered titles of the other pages.
            title = (titles or {}).get(extras[page - PAGES], EXTRAS[extras[page - PAGES]][0])
            ImageDraw.Draw(footer).text((5.5, 25), title, font=bold, fill=TITLE_INK, anchor="lm")
        for tab in range(PAGES):
            # The tab as it looks selected on its own page, idle on another.
            source = old[tab] if tab == page else old[(tab + 1) % PAGES]
            tile = source.crop(tile_box(icon_left(tab, PAGES)))
            footer.paste(tile, tile_box(icon_left(tab, tabs))[:2])
        for slot, name in enumerate(extras, PAGES):
            left = icon_left(slot, tabs)
            if page == slot:
                footer.paste(old[0].crop(tile_box(icon_left(0, PAGES))), tile_box(left)[:2])
                ground = footer.getpixel((left + ICON_SIZE // 2, 7))
            else:
                ground = BAR
            ImageDraw.Draw(footer).rectangle((left - 1, ICON_TOP - 1, left + ICON_SIZE, ICON_TOP + ICON_SIZE), fill=ground)
            glyph = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), SELECTED if page == slot else IDLE)
            glyph.putalpha(EXTRAS[name][1]())
            footer.alpha_composite(glyph, (left, ICON_TOP))
        ImageDraw.Draw(footer).text((1164.5, 25), f"{page + 1} / {tabs}", font=regular, fill=COUNT_INK, anchor="rm")
        path = ART / f"{stem}-{page}.png"
        footer.save(path)
        written.append(path)
    return written


def draw(fonts):
    old = [Image.open(ART / f"footer-{page}.png").convert("RGBA") for page in range(PAGES)]
    written = []
    for stem, _, extras in SETS:
        written += draw_set(old, fonts, stem, extras)
    for stem, _, extras in BM3_SETS:
        written += draw_set(old, fonts, stem, extras, {"mhd": BM3_TITLE}, (PAGES,))
    for stem, _, extras in MG_SETS:
        written += draw_set(old, fonts, stem, extras, {"mhd": MG_TITLE}, (PAGES,))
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
