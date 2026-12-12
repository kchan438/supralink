"""Build the Intake & Fuel backplate and update its slots (run with Pillow)."""
import argparse
import json
from pathlib import Path
import re
import zlib

from PIL import Image, ImageDraw, ImageFont

from footer_icons import ART
from topic_art import array, layout_code
from oil_cooling_art import W, H, INK, FILL, EDGE, RULE, OIL, COOLING

ASSETS = ART / "intake-fuel"
CARDS = (
    (OIL, "INTAKE", "intake-mushroom-filter", (
        ("INTAKE AIR", "INTAKE_TEMP", 40, 200, "drivepeak"),
        ("PRE-THROTTLE TEMP", "PRE_THROTTLE_TEMP", 40, 220, "drivepeak"),
        ("OUTSIDE AIR", "AMBIENT_TEMP", -20, 140, "drivepeak"),
        ("MANIFOLD PRESS.", "INTAKE_MANIFOLD_PRESSURE", -15, 25, None),
    ), (("Intake − outside", "HEAT_SOAK_DELTA"), ("Peak boost", "PEAK_BOOST"))),
    (COOLING, "FUEL", "fuel-injector", (
        ("HIGH-PRESS. RAIL", "RAIL_PRESSURE", 0, 3000, "rail_target_value"),
        ("FUEL REMAINING", "FUEL_REMAINING", 0, 52, None),
        ("MEASURED LAMBDA", "LAMBDA", .5, 1.5, None),
        ("FUEL TEMPERATURE", "FUEL_TEMPERATURE", 20, 180, "drivepeak"),
    ), (("Rail vs target", "RAIL_ERROR"), ("Peak fuel flow (kg/h)", "PEAK_FUEL_FLOW"))),
)


def build(font, regular):
    bold = {n: ImageFont.truetype(font, n) for n in (16, 17, 19)}
    small = ImageFont.truetype(regular, 15)
    image = Image.new("RGB", (W, H))
    draw = ImageDraw.Draw(image)
    slots = []
    for card, title, icon, rows, facts in CARDS:
        left, right = card[0], card[2] - 20
        draw.rounded_rectangle(card, radius=12, fill=FILL, outline=EDGE, width=1)
        glyph = Image.open(ASSETS / f"{icon}.png").convert("RGBA")
        image.paste(glyph, (left + 23, 34 - glyph.height // 2), glyph)
        draw.text((left + 76, 42), title, font=bold[19], fill=INK, anchor="ls")
        draw.text((left + 221, 70), "Now", font=small, fill=INK, anchor="ls")
        draw.text((right, 70), "Target / peak" if title == "FUEL" else "Drive peak",
                  font=small, fill=INK, anchor="rs")
        row_height = 228 // len(rows)
        for i, (caption, key, low, high, right_value) in enumerate(rows):
            y = 84 + (row_height - 57) // 2 + row_height * i
            assert bold[16].getlength(caption) < 221 - 24 - 5, caption
            draw.text((left + 24, y + 23), caption, font=bold[16], fill=INK, anchor="ls")
            slots.extend((
                ["rowvalue", key, left + 221, y, 112, 26, 0, 0],
                ["intake_fuel_bar", key, left + 336, y + 9, 150, 13, low, high],
            ))
            if right_value:
                peak_key = "RAIL_REQUEST" if right_value == "rail_target_value" else key
                slots.append([right_value, peak_key, left + 491, y + 2, 58, 21, 0, 0])
            if i < len(rows) - 1:
                divider = 78 + row_height * (i + 1)
                draw.line((left + 24, divider, right, divider), fill=RULE)
        draw.line((left + 24, 314, right, 314), fill=EDGE)
        for i, (caption, key) in enumerate(facts):
            x = left + 24 + 255 * i
            draw.text((x, 343), caption, font=bold[16], fill=INK, anchor="ls")
            slots.append(["value", key, x, 350, 225, 24, 0, 0])
    image.save(ART / "page-2.png")
    path = ART / "layout.json"
    pages = json.loads(path.read_text())
    pages[1] = slots
    path.write_text("[\n" + ",\n".join(" [\n" + ",\n".join(
        "  " + json.dumps(row) for row in page) + "\n ]" for page in pages) + "\n]\n")


def update_atlas(path):
    """Replace page 2 while preserving the deployed font and other pages."""
    code = path.read_text()
    palette = re.search(r"palette\[\]=\{([^}]+)\}", code)[1]
    rgb = [int(v) for v in palette.split(",") if v.strip()][3:145*3]
    reference = Image.new("P", (1, 1))
    reference.putpalette(rgb + [0]*(768-len(rgb)))
    black = next(i for i in range(144) if rgb[3*i:3*i+3] == [0, 0, 0])
    image = Image.open(ART / "page-2.png").convert("RGB")
    indices = image.quantize(palette=reference, dither=Image.Dither.NONE).tobytes()
    opaque = bytes((i if i<144 else black)+1 for i in range(256))
    background = array("background2", zlib.compress(indices.translate(opaque), 9))
    code, count = re.subn(r"static const unsigned char background2\[\]=\{[^}]+\};\n",
                          lambda _: background, code, count=1)
    if count != 1:
        raise ValueError("Existing atlas has no page 2 backplate")
    path.write_text(code.split("enum Key {", 1)[0] + layout_code())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--font", default="DejaVuSans-Bold.ttf")
    parser.add_argument("--regular", default="DejaVuSans.ttf")
    parser.add_argument("--atlas", type=Path, help="update page 2 in this existing atlas")
    args = parser.parse_args()
    build(args.font, args.regular)
    if args.atlas:
        update_atlas(args.atlas)
