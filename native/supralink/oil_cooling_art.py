"""Generate artwork/page-1.png and the page-1 slots in artwork/layout.json.

Oil & Cooling shows the oil readings on the left and the cooling readings on
the right, in the row pattern of Cylinder Ignition: one row per reading with
its value, a bar and its drive peak, and below a rule the readings without a
bar. The backplate holds the cards, the icons, the captions and the column
heads in Segoe UI. topic_screen.h draws the values, the bars with their scale
ends, the zones and markers, the drive peaks and the amber legend ticks beside
"Calculated minimum" and "Turbo pump target", the markers those values set on a bar.

Usage (Python with Pillow):  python3 oil_cooling_art.py [--fonts DIR]
"""
import argparse
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
ART = HERE / "artwork"
W, H = 1172, 400
INK, FILL, EDGE, RULE = (183, 202, 217), (1, 3, 3), (23, 83, 99), (10, 30, 37)
OIL, COOLING = (12, 8, 580, 392), (592, 8, 1160, 392)
LABEL_X, VALUE_X, VALUE_W = 24, 168, 120              # offsets from the card's left edge
BAR_X, BAR_W, BAR_H, PEAK_X, PEAK_W = 296, 162, 14, 474, 74
ROW_TOP, ROW_PITCH, ROW_TEXT, PEAK_TEXT = 84, 54, 26, 22
# One centre line per row: the caps of the caption (Segoe UI Bold 19, the row
# captions of Cylinder Ignition) fill y+8..y+20 beside the bar (y+8..y+21), the
# runtime digits of the value (y+5..y+23) and of the drive peak (y+7..y+22).
CAPTION, CAPTION_BASE, CAPTION_CAPS = 19, 21, 13
FACT_RULE, FACT_CAPTION, FACT_TEXT, FACT_TOP, FACT_W = 302, 329, 17, 336, 156
LEGEND_GAP = 10                                       # caption after the runtime legend tick
# Rows: caption, key, bar kind, bar range (the renderer derives thermal ranges).
ROWS = {OIL: (("PRESSURE", "OIL_PRESSURE", "rowbar", 0, 90),
              ("MARGIN", "OIL_PRESSURE_MARGIN", "marginbar", -15, 45),
              ("OIL TEMP", "OIL_TEMP", "thermal", 0, 0),
              ("ENGINE SPEED", "RPM", "rowbar", 0, 7000)),
        COOLING: (("COOLANT", "COOLANT_TEMP_F", "thermal", 0, 0),
                  ("RADIATOR", "RADIATOR_OUTLET_TEMP", "thermal", 0, 0),
                  ("RADIATOR FAN\nREQUEST", "FAN_REQUEST_PERCENT", "rowbar", 0, 100),
                  ("TURBO PUMP\nSPEED", "TURBO_PUMP_SPEED_RPM", "rowbar", 0, 255))}
# Readings without a bar: caption, slot kind, key, column (from LABEL_X), width;
# True draws a legend tick.
FACTS = {OIL: (("Calculated minimum", "value", "OIL_PRESSURE_MIN", 0, FACT_W, True),
               ("Status", "status", "OIL_PRESSURE_MARGIN", 200, 310, False)),
         COOLING: (("Engine \u2212 radiator", "value", "COOLANT_RADIATOR_DELTA", 0, FACT_W, False),
                   ("Turbo pump target", "value", "TURBO_PUMP_TARGET_RPM", 180, FACT_W, True),
                   ("Turbo pump current", "value", "TURBO_PUMP_CURRENT_AMPS", 360, FACT_W, False))}
TITLES = {OIL: ("OIL", "oil-can.png", 26), COOLING: ("COOLING", "coolant-thermometer.png", 28)}


def row_top(i):
    return ROW_TOP + ROW_PITCH * i


def slots():
    rows = []
    for card in (OIL, COOLING):
        x0 = card[0]
        for i, (_, key, kind, low, high) in enumerate(ROWS[card]):
            y = row_top(i)
            rows += [["rowvalue", key, x0 + VALUE_X, y, VALUE_W, ROW_TEXT, 0, 0],
                     [kind, key, x0 + BAR_X, y + 8, BAR_W, BAR_H, low, high],
                     ["drivepeak", key, x0 + PEAK_X, y + 2, PEAK_W, PEAK_TEXT, 0, 0]]
        for _, kind, key, column, width, _ in FACTS[card]:
            rows.append([kind, key, x0 + LABEL_X + column, FACT_TOP, width, ROW_TEXT, 0, 0])
    return rows


def write_layout():
    path = ART / "layout.json"
    pages = json.loads(path.read_text(encoding="utf-8"))
    pages[0] = slots()
    text = "[\n" + ",\n".join(" [\n" + ",\n".join("  " + json.dumps(row) for row in page) + "\n ]"
                              for page in pages) + "\n]\n"
    path.write_bytes(text.encode())
    return path


def icon(name, height):
    from PIL import Image
    im = Image.open(HERE / name).convert("RGBA")
    return im.resize((round(im.width * height / im.height), height), Image.Resampling.LANCZOS)


def draw(fonts):
    from PIL import Image, ImageDraw, ImageFont
    bold = lambda size: ImageFont.truetype(str(fonts / "segoeuib.ttf"), size)
    light = lambda size: ImageFont.truetype(str(fonts / "segoeuisl.ttf"), size)
    im = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(im)
    for card in (OIL, COOLING):
        x0, right = card[0], card[2] - 28
        d.rounded_rectangle(card, radius=12, fill=FILL, outline=EDGE, width=1)
        title, name, height = TITLES[card]
        glyph = icon(name, height)
        im.paste(glyph, (x0 + LABEL_X, 34 - height // 2 - 1), glyph)
        d.text((x0 + LABEL_X + glyph.width + 14, 42), title, font=bold(19), fill=INK, anchor="ls")
        for x, text in ((VALUE_X, "Now"), (PEAK_X, "Drive peak")):
            d.text((x0 + x, 72), text, font=light(15), fill=INK, anchor="ls")
        rows = ROWS[card]
        # The caps height the row centre line assumes.
        assert bold(CAPTION).getbbox("H", anchor="ls")[1] == -CAPTION_CAPS
        for i, (caption, *_rest) in enumerate(rows):
            y = row_top(i)
            lines = caption.splitlines()
            font = bold(CAPTION if len(lines) == 1 else 17)
            for line_no, line in enumerate(lines):
                baseline = y + CAPTION_BASE + (2 * line_no - len(lines) + 1) * 9
                d.text((x0 + LABEL_X, baseline), line, font=font, fill=INK, anchor="ls")
                assert LABEL_X + font.getlength(line) < VALUE_X - 8, line
            if i < len(rows) - 1:
                d.line((x0 + LABEL_X, y + 48, right, y + 48), fill=RULE)
        d.line((x0 + LABEL_X, FACT_RULE, right, FACT_RULE), fill=EDGE)
        facts = FACTS[card]
        for k, (caption, _, _, column, _, legend) in enumerate(facts):
            x = x0 + LABEL_X + column + (LEGEND_GAP if legend else 0)
            # Captions end before the next column.
            end = x0 + LABEL_X + facts[k + 1][3] - 12 if k + 1 < len(facts) else right
            font = bold(FACT_TEXT) if x + bold(FACT_TEXT).getlength(caption) < end else bold(FACT_TEXT - 1)
            assert x + font.getlength(caption) < end, caption
            d.text((x, FACT_CAPTION), caption, font=font, fill=INK, anchor="ls")
    out = ART / "page-1.png"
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
