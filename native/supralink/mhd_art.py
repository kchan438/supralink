"""Generate artwork/page-6.png, the backplate of the MHD+ page.

Matches the other topic backplates: black page, rounded cards with a teal edge,
captions in Segoe UI Bold 19 px and notes in Segoe UI Semilight 17 px. Tile
labels, the active and pending tiles, the status line and engine speed are drawn
by mhd_screen.h, which also owns the tile boxes; resources.py places the touch
targets on the same boxes.

Usage (Python with Pillow):  python3 mhd_art.py [--fonts DIR]
"""
import argparse
import re
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ART = Path(__file__).with_name("artwork")
W, H = 1172, 400
INK, FILL, EDGE, TILE = (183, 202, 217), (1, 3, 3), (23, 83, 99), (7, 21, 27)


def tiles():
    """The touch tile boxes (x, y, w, h) from mhd_screen.h, in mhdui tile order."""
    source = Path(__file__).with_name("mhd_screen.h").read_text(encoding="utf-8")
    table = re.search(r"tiles\[mhdui::TILES\]=\{(.*?)\};", source, re.S).group(1)
    boxes = [tuple(map(int, box)) for box in re.findall(r"\{(\d+),(\d+),(\d+),(\d+)\}", table)]
    if len(boxes) != 7:
        raise ValueError("mhd_screen.h must list seven MHD+ tiles")
    return boxes


TILES = tiles()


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
    for x, y, text in ((40, 42, "ENGINE MAP"), (621, 42, "MAX COOLING"), (621, 241, "EXHAUST FLAP")):
        d.text((x, y), text, font=bold, fill=INK, anchor="ls")
    # mhd_screen.h fills an active tile 4 px inside and rings it 2 px inside;
    # a 6 px corner keeps both within the outline.
    for x, y, w, h in TILES:
        d.rounded_rectangle((x, y, x + w - 1, y + h - 1), radius=6, fill=TILE, outline=EDGE, width=1)
    # The status line sits at y 306 in the left card; the notes go below it.
    for x, y, text in ((40, 362, "No readback from MHD: the last map the DME accepted is shown."),
                       (40, 384, "Touch a tile or press OPTION for MHD+ controls."),
                       (621, 176, "Tap ON again to switch off. ON needs the engine running."),
                       (621, 362, "Tap a held position again to return the flap to auto."),
                       (621, 384, "Stock DME actuator control, not part of MHD.")):
        d.text((x, y), text, font=small, fill=INK, anchor="ls")
    out = ART / "page-6.png"
    im.save(out)
    print("wrote:", out)


if __name__ == "__main__":
    main()
