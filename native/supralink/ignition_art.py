"""Generate artwork/page-4.png and the page-4 slots in artwork/layout.json.

Cylinder Ignition shows a table with one row per cylinder: the angle, a bar of
the deviation from the median, the deviation now and its minimum this drive.
An Engine timing card holds the median, the spread, the DME angles and the
worst cylinder of the drive. The backplate matches the other topic pages:
black page, rounded cards with a teal edge, captions in Segoe UI Bold and
notes in Segoe UI Semilight. topic_screen.h draws the values, the bars with
their caution and critical zones and the scale above them, which follow the
warning limits in Options.

Usage (Python with Pillow):  python3 ignition_art.py [--fonts DIR]
"""
import argparse
import json
from pathlib import Path

ART = Path(__file__).with_name("artwork")
W, H = 1172, 400
INK, FILL, EDGE, RULE = (183, 202, 217), (1, 3, 3), (23, 83, 99), (10, 30, 37)
TABLE, TIMING = (12, 8, 800, 392), (812, 8, 1160, 392)
ROW_TOP, ROW_PITCH, ROW_TEXT = 104, 42, 24       # row top, row spacing, number size
ANGLE_X, BAR_X, BAR_W, BAR_H, NOW_X, MIN_X = 124, 262, 268, 14, 556, 680
BAR_SPAN = 8                                      # degrees each side; wider if the critical limit needs it
TIMING_X, VALUE_X, VALUE_RIGHT, TIMING_TEXT = 841, 980, 1134, 28
# Engine timing rows: caption, slot kind and key, top of the row. None draws a rule.
TIMING_ROWS = (("Median", "median", "IGN_FIRE_ANGLE_CYL_1", 58),
               ("Spread", "spread", "IGN_FIRE_ANGLE_CYL_1", 104),
               None,
               ("Output angle", "rightvalue", "IGN_OUTPUT_ANGLE", 164),
               ("Actual angle", "rightvalue", "IGN_ACTUAL_ANGLE", 210),
               ("Torque target", "rightvalue", "IGN_TORQUE_TARGET_ANGLE", 256),
               None,
               ("Worst this drive", "worst", "IGN_FIRE_ANGLE_CYL_1", 316))
RULES = (154, 306)


def baseline(top, size):
    """Baseline of a runtime number drawn at top (58/64 of its size)."""
    return top + round(58 * size / 64)


def slots():
    rows = []
    for i in range(6):
        key, y = f"IGN_FIRE_ANGLE_CYL_{i + 1}", ROW_TOP + ROW_PITCH * i
        rows += [["value", key, ANGLE_X, y, BAR_X - ANGLE_X - 8, ROW_TEXT, 0, 0],
                 ["zonebar", key, BAR_X, y + 6, BAR_W, BAR_H, -BAR_SPAN, BAR_SPAN],
                 ["delta", key, NOW_X, y, MIN_X - NOW_X - 12, ROW_TEXT, 0, 0],
                 ["drivemin", key, MIN_X, y + 2, TABLE[2] - 20 - MIN_X, ROW_TEXT - 2, 0, 0]]
    for row in TIMING_ROWS:
        if row is None:
            continue
        _, kind, key, y = row
        x = TIMING_X if kind == "worst" else VALUE_X
        rows.append([kind, key, x, y, VALUE_RIGHT - x, TIMING_TEXT, 0, 0])
    return rows


def write_layout():
    path = ART / "layout.json"
    pages = json.loads(path.read_text(encoding="utf-8"))
    pages[3] = slots()
    text = "[\n" + ",\n".join(" [\n" + ",\n".join("  " + json.dumps(row) for row in page) + "\n ]"
                              for page in pages) + "\n]\n"
    path.write_bytes(text.encode())
    return path


def draw(fonts):
    from PIL import Image, ImageDraw, ImageFont
    bold = lambda size: ImageFont.truetype(str(fonts / "segoeuib.ttf"), size)
    light = lambda size: ImageFont.truetype(str(fonts / "segoeuisl.ttf"), size)
    im = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(im)
    for box in (TABLE, TIMING):
        d.rounded_rectangle(box, radius=12, fill=FILL, outline=EDGE, width=1)
    d.text((41, 42), "CYLINDER IGNITION ANGLES", font=bold(19), fill=INK, anchor="ls")
    d.text((41, 66), "Each cylinder against the median of all six", font=light(17), fill=INK, anchor="ls")
    # Column heads share a baseline with the runtime scale above the bars.
    for x, text in ((ANGLE_X, "Angle"), (NOW_X, "Now"), (MIN_X, "Drive min")):
        d.text((x, 92), text, font=light(15), fill=INK, anchor="ls")
    for i in range(6):
        y = ROW_TOP + ROW_PITCH * i
        d.text((41, baseline(y, ROW_TEXT)), f"CYL {i + 1}", font=bold(19), fill=INK, anchor="ls")
        if i < 5:
            d.line((41, y + 34, TABLE[2] - 28, y + 34), fill=RULE)
    d.text((41, 378), "Reported crank angles, not knock-retard measurements", font=light(17), fill=INK, anchor="ls")
    d.text((TIMING_X, 42), "ENGINE TIMING", font=bold(19), fill=INK, anchor="ls")
    caption = bold(17)
    for row in TIMING_ROWS:
        if row is None:
            continue
        text, _, _, y = row
        d.text((TIMING_X, baseline(y, TIMING_TEXT)), text, font=caption, fill=INK, anchor="ls")
        # Runtime values end at VALUE_RIGHT; keep the captions clear of the value column.
        assert TIMING_X + caption.getlength(text) < VALUE_X - 8 or row[1] == "worst", text
    for y in RULES:
        d.line((TIMING_X, y, VALUE_RIGHT, y), fill=EDGE)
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
    print("wrote:", write_layout())


if __name__ == "__main__":
    main()
