"""Footers of the six-tab page list including the Trackday all-in-one page.

artwork/footer5-{0..4}.png hold the original five-tab master footers. This
script moves their titles, idle and selected icons onto the six-tab positions,
adds the Trackday tab with its checkered-flag icon and writes
artwork/footer-{0..5}.png (images 52000-52005).
"""
import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

import footer_icons
from footer_icons import ICON_TOP, IDLE, SELECTED, WIDTH
from footer_layout import BUTTON_WIDTH, ICON_SIZE, TAB_ACTIONS, button_left

ART = Path(__file__).with_name("artwork")
HEIGHT = 46
OLD_PAGES = 5
TABS = len(TAB_ACTIONS)
TRACKDAY_TAB = TABS - 1
TITLE = "Trackday"
BAR, RULE = (6, 11, 15, 255), (35, 64, 75, 255)
TITLE_INK, COUNT_INK = (210, 232, 248, 255), (164, 189, 202, 255)
TILE = (-16, 2, ICON_SIZE + 16, HEIGHT - 2)
TITLE_RIGHT = 198


def icon_left(tab, count):
    return button_left(tab, count, WIDTH) + (BUTTON_WIDTH - ICON_SIZE) // 2


def tile_box(left):
    return (left + TILE[0], TILE[1], left + TILE[2], TILE[3])


def draw(fonts):
    old = [Image.open(ART / f"footer5-{page}.png").convert("RGBA") for page in range(OLD_PAGES)]
    bold = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 19)
    regular = ImageFont.truetype(str(fonts / "segoeui.ttf"), 17)
    written = []
    for page in range(TABS):
        footer = Image.new("RGBA", (WIDTH, HEIGHT), BAR)
        ImageDraw.Draw(footer).line((0, 0, WIDTH - 1, 0), fill=RULE)
        if page < OLD_PAGES:
            footer.paste(old[page].crop((0, 1, TITLE_RIGHT, HEIGHT)), (0, 1))
        else:
            ImageDraw.Draw(footer).text((5.5, 25), TITLE, font=bold, fill=TITLE_INK, anchor="lm")
        for tab in range(OLD_PAGES):
            source = old[tab] if tab == page else old[(tab + 1) % OLD_PAGES]
            tile = source.crop(tile_box(icon_left(tab, OLD_PAGES)))
            footer.paste(tile, tile_box(icon_left(tab, TABS))[:2])
        left = icon_left(TRACKDAY_TAB, TABS)
        if page == TRACKDAY_TAB:
            footer.paste(old[0].crop(tile_box(icon_left(0, OLD_PAGES))), tile_box(left)[:2])
            ground = footer.getpixel((left + ICON_SIZE // 2, 7))
        else:
            ground = BAR
        ImageDraw.Draw(footer).rectangle((left - 1, ICON_TOP - 1, left + ICON_SIZE, ICON_TOP + ICON_SIZE), fill=ground)
        glyph = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), SELECTED if page == TRACKDAY_TAB else IDLE)
        glyph.putalpha(footer_icons.ICONS[TRACKDAY_TAB]())
        footer.alpha_composite(glyph, (left, ICON_TOP))
        ImageDraw.Draw(footer).text((1164.5, 25), f"{page + 1} / {TABS}", font=regular, fill=COUNT_INK, anchor="rm")
        footer = footer_icons.draw_icons(footer, page)
        path = ART / f"footer-{page}.png"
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
