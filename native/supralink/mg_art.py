"""Generate artwork/page-8.png, the backplate of the MG Flasher page.

The installer's MG Flasher choice shows this page in the MHD+ slot (page_list.h,
tuning_option.h). It matches the MHD+ and Bootmod3 backplates: black page,
rounded cards with a teal edge, captions in Segoe UI Bold 19 px and notes in
Segoe UI Semilight 17 px, on the same tile boxes (mhd_screen.h). Tile labels,
the active and pending tiles, the status lines and the slot, Max Cooling and
flap states are drawn by mg_screen.h.

Usage (Python with Pillow):  python3 mg_art.py [--fonts DIR]
"""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

from mhd_art import EDGE, FILL, INK, TILE, TILES

ART = Path(__file__).with_name("artwork")
W, H = 1172, 400


def main():
    p = argparse.ArgumentParser()
    windows_fonts = (Path("C:/Windows/Fonts"), Path("/mnt/c/Windows/Fonts"))
    p.add_argument("--fonts", type=Path, default=next((d for d in windows_fonts if d.is_dir()), Path(".")),
                   help="directory with segoeuib.ttf and segoeuisl.ttf")
    args = p.parse_args()
    bold = ImageFont.truetype(str(args.fonts / "segoeuib.ttf"), 19)
    small = ImageFont.truetype(str(args.fonts / "segoeuisl.ttf"), 17)
    im = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(im)
    for box in ((12, 7, 579, 392), (593, 7, 1160, 196), (593, 206, 1160, 392)):
        d.rounded_rectangle(box, radius=12, fill=FILL, outline=EDGE, width=1)
    for x, y, text in ((40, 42, "MAP SLOT"), (621, 42, "MAX COOLING"), (621, 241, "EXHAUST FLAP")):
        d.text((x, y), text, font=bold, fill=INK, anchor="ls")
    for x, y, w, h in TILES:
        d.rounded_rectangle((x, y, x + w - 1, y + h - 1), radius=6, fill=TILE, outline=EDGE, width=1)
    # mg_screen.h writes the status in up to two lines from y 300; one note below.
    for x, y, text in ((40, 384, "Tap the active slot again for slot 0. OPTION: more."),
                       (621, 176, "Tap ON again to switch Max Cooling off."),
                       (621, 362, "Tap a lit position again for OEM control."),
                       (621, 384, "Custom Code 7.3 to 7.3.4, ENET only.")):
        d.text((x, y), text, font=small, fill=INK, anchor="ls")
    out = ART / "page-8.png"
    im.save(out)
    print("wrote:", out)


if __name__ == "__main__":
    main()
