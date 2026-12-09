"""Generate artwork/page-4.png, the backplate of the G Meter page.

The left card holds the g circle: three dark disc bands, the 0.5, 1.0 and
1.5 g rings, the axes and their labels. At runtime g_meter_screen.h tints the
disc bands inside the reach area, the highest g of the drive in each 5 degree
direction, so rings, axes and labels stay on top, and draws the live dot. The
right side follows the row pattern of Oil & Cooling: G FORCES with one row for
lateral, longitudinal and combined g (value, bar, drive peak), and OIL IN
CORNERS with the oil pressure, the minimum of the last completed turn, the RPM
at that minimum and the side of the turn. The backplate holds the cards, the
captions, the column heads and the legends in Segoe UI; the renderer draws the
values, the bars with their scale ends, the ticks and the pointers.

The geometry constants are shared with namespace topics::meter in
g_meter_screen.h; test_g_meter_art.py checks that they agree.

Usage (Python with Pillow):  python3 g_meter_art.py [--fonts DIR]
"""
import argparse
from pathlib import Path

HERE = Path(__file__).resolve().parent
ART = HERE / "artwork"
W, H = 1172, 400
INK, FILL, EDGE, RULE = (183, 202, 217), (1, 3, 3), (23, 83, 99), (10, 30, 37)
INKS = ("b7cad9", "00a9fa", "39ca77", "ffb020", "ff4d4f", "fafafa")
METER, FORCES, OIL = (12, 8, 452, 392), (464, 8, 1160, 240), (464, 248, 1160, 392)
# Shared with g_meter_screen.h.
CENTER_X, CENTER_Y, RADIUS = 232, 214, 146            # the 1.5 g ring
ROW_TOP, ROW_PITCH, NOW_X, NOW_W = 84, 50, 646, 140
BAR_X, BAR_W, BAR_H, PEAK_X, PEAK_W = 794, 220, 14, 1050, 88
OIL_TOP, RPM_X, RPM_BASE = 288, 1010, 282
FACT_X, FACT_PITCH, FACT_TOP, FACT_W = 488, 224, 356, 200
# The disc bands from the outside in, exact palette colours (topic_art.py).
# The renderer tints exactly these inside the reach area.
BANDS = ((1.5, (0x07, 0x15, 0x1b)), (1.0, (0x0a, 0x1c, 0x23)), (0.5, (0x0c, 0x24, 0x2c)))
RING, HALF_RING, AXIS = (0x70, 0x9b, 0xa9), (0x53, 0x77, 0x82), (0x2d, 0x48, 0x51)
LABEL_X, CAPTION, CAPTION_BASE, RIGHT = 24, 19, 21, 24   # offsets inside a card
ROWS = ("LATERAL", "LONGITUDINAL", "COMBINED")
FACTS = ("Last turn minimum", "RPM at minimum", "Turn")


def ink(band, shade=16):
    return tuple(round(v * shade / 16) for v in bytes.fromhex(INKS[band]))


def row_top(i):
    return ROW_TOP + ROW_PITCH * i


def ring(g):
    return g * RADIUS / 1.5


def draw(fonts):
    from PIL import Image, ImageDraw, ImageFont
    bold = lambda size: ImageFont.truetype(str(fonts / "segoeuib.ttf"), size)
    light = lambda size: ImageFont.truetype(str(fonts / "segoeuisl.ttf"), size)
    im = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(im)
    for card in (METER, FORCES, OIL):
        d.rounded_rectangle(card, radius=12, fill=FILL, outline=EDGE, width=1)

    # --- G METER: title, legend, disc ------------------------------------------
    x0, right = METER[0] + LABEL_X, METER[2] - 22
    d.text((x0, 42), "G METER", font=bold(19), fill=INK, anchor="ls")
    text = "Reached this drive"
    lx = right - d.textlength(text, font=light(15))
    d.text((lx, 42), text, font=light(15), fill=INK, anchor="ls")
    d.rectangle((lx - 22, 30, lx - 8, 43), fill=ink(1, 4), outline=ink(1, 12))
    lx -= 40 + d.textlength("Live", font=light(15))
    d.text((lx, 42), "Live", font=light(15), fill=INK, anchor="ls")
    d.ellipse((lx - 19, 30, lx - 7, 42), fill=ink(0, 1))
    d.ellipse((lx - 18, 31, lx - 8, 41), fill=ink(5))
    for g, color in BANDS:
        r = ring(g)
        d.ellipse((CENTER_X - r, CENTER_Y - r, CENTER_X + r, CENTER_Y + r), fill=color)
    d.line((CENTER_X - RADIUS, CENTER_Y, CENTER_X + RADIUS, CENTER_Y), fill=AXIS)
    d.line((CENTER_X, CENTER_Y - RADIUS, CENTER_X, CENTER_Y + RADIUS), fill=AXIS)
    for g, color, width in ((.5, HALF_RING, 1), (1.0, RING, 2), (1.5, RING, 2)):
        r = ring(g)
        d.ellipse((CENTER_X - r, CENTER_Y - r, CENTER_X + r, CENTER_Y + r), outline=color, width=width)
        # Up and left of the ring, where it crosses 45 degrees.
        d.text((CENTER_X - r * .7 - 4, CENTER_Y - r * .7 - 2), f"{g:.1f} g", font=light(14), fill=INK, anchor="rs")
    d.text((CENTER_X, CENTER_Y - RADIUS - 9), "BRAKE", font=bold(16), fill=ink(4), anchor="ms")
    d.text((CENTER_X, CENTER_Y + RADIUS + 23), "ACCEL", font=bold(16), fill=ink(2), anchor="ms")
    d.text((CENTER_X - RADIUS - 9, CENTER_Y + 6), "LEFT", font=bold(16), fill=ink(1), anchor="rs")
    d.text((CENTER_X + RADIUS + 9, CENTER_Y + 6), "RIGHT", font=bold(16), fill=ink(1), anchor="ls")

    # --- G FORCES: legend, column heads, row captions ----------------------------
    x0, right = FORCES[0] + LABEL_X, FORCES[2] - RIGHT
    d.text((x0, 42), "G FORCES", font=bold(19), fill=INK, anchor="ls")
    text = "Held for 1 s"
    lx = right - d.textlength(text, font=light(15))
    d.text((lx, 42), text, font=light(15), fill=INK, anchor="ls")
    d.rectangle((lx - 12, 29, lx - 10, 42), fill=ink(5))
    for x, text in ((NOW_X, "Now"), (PEAK_X, "Drive peak")):
        d.text((x, 72), text, font=light(15), fill=INK, anchor="ls")
    assert bold(CAPTION).getbbox("H", anchor="ls")[1] == -13
    for i, caption in enumerate(ROWS):
        y = row_top(i)
        d.text((x0, y + CAPTION_BASE), caption, font=bold(CAPTION), fill=INK, anchor="ls")
        assert x0 + bold(CAPTION).getlength(caption) < NOW_X - 8, caption
        if i < len(ROWS) - 1:
            d.line((x0, y + 46, right, y + 46), fill=RULE)

    # --- OIL IN CORNERS -----------------------------------------------------------
    x0, right = OIL[0] + LABEL_X, OIL[2] - RIGHT
    d.text((x0, RPM_BASE), "OIL IN CORNERS", font=bold(19), fill=INK, anchor="ls")
    d.text((RPM_X - 10, RPM_BASE), "Engine speed", font=light(15), fill=INK, anchor="rs")
    d.text((x0, OIL_TOP + CAPTION_BASE), "PRESSURE", font=bold(CAPTION), fill=INK, anchor="ls")
    d.line((x0, 334, right, 334), fill=EDGE)
    for k, caption in enumerate(FACTS):
        x = FACT_X + k * FACT_PITCH
        if k == 0:   # the amber tick this minimum sets on the pressure bar
            d.rectangle((x, 352 - 13, x + 2, 352), fill=ink(3))
            x += 10
        d.text((x, 352), caption, font=bold(17), fill=INK, anchor="ls")
        assert x + bold(17).getlength(caption) < FACT_X + (k + 1) * FACT_PITCH - 12, caption
    out = ART / "page-4.png"
    im.save(out)
    return out


def main():
    p = argparse.ArgumentParser()
    windows_fonts = (Path("C:/Windows/Fonts"), Path("/mnt/c/Windows/Fonts"))
    p.add_argument("--fonts", type=Path, default=next((d for d in windows_fonts if d.is_dir()), Path(".")),
                   help="directory with segoeuib.ttf and segoeuisl.ttf")
    args = p.parse_args()
    print("wrote:", draw(args.fonts))


if __name__ == "__main__":
    main()
