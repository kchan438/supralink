"""Generate artwork/page-trackday.png and assets/generated/trackday_atlas.inc.

Reads native/supralink/trackday_tokens.json as single source of truth for the
sandboxed 256-color Trackday palette (trackdayPalette[768]) and the 1172 x 400
card backplate (trackdayBackplate). Leaves topic_atlas.inc and existing pages
100% untouched.

Geometry constants are shared with namespace topics::td in trackday_screen.h;
test_trackday_art.py checks that they agree.
"""
import argparse
from pathlib import Path
import zlib

from PIL import Image, ImageDraw, ImageFont

import trackday_tokens

HERE = Path(__file__).resolve().parent
ART = HERE / "artwork"
DEFAULT_OUT = HERE.parents[1] / "assets" / "generated" / "trackday_atlas.inc"
W, H = 1172, 400

# Shared geometry in 1172 x 400 body coordinates (verified by test_trackday_art.py).
G_CARD_X, G_CARD_Y, G_CARD_W, G_CARD_H = 12, 8, 430, 384
G_CENTER_X, G_CENTER_Y, G_RADIUS = 227, 183, 99  # 0.5/1.0/1.5 g = exact 33/66/99 px!
G_DIVIDER_Y, G_READOUT_LABEL_Y, G_READOUT_VAL_Y = 330, 336, 356
G_LAT_X, G_LONG_X, G_TOTAL_X = 28, 227, 426

VITAL_COL1_X, VITAL_COL2_X = 454, 812
VITAL_ROW1_Y, VITAL_ROW2_Y = 8, 204
VITAL_W, VITAL_H = 348, 188
# 319 px bar width gives exact integer segments for 40-seg temps (5 F x 40)
# and 40-seg oil pressure (2.5 PSI x 40): 40*7 + 39*1 = 319 px!
VITAL_BAR_DX, VITAL_BAR_DY, VITAL_BAR_W, VITAL_BAR_H = 14, 88, 319, 18
VITAL_HERO_DY, VITAL_SCALE_DY, VITAL_CAPTION_DY = 32, 115, 152
CARD_RADIUS = 9

# Fixed palette slot layout inside trackdayPalette (256 entries, 0..255).
TD_BG = 1
TD_PANEL = 2
TD_BADGE_BG = 3
TD_BORDER = 4
TD_WHITE = 5
TD_TRACK = 6
TD_MUTED_TRACK = 7
TD_RING_MAJOR = 8
TD_RING_MINOR = 9
TD_CROSSHAIR = 10
TD_ZONE_COLD = 11
TD_ZONE_OPERATING = 12
TD_ZONE_WARN = 13
TD_ZONE_CRITICAL = 14
TD_NEEDLE = 15
TD_NOTICE_BG = 16

TD_RAMP_NEUTRAL = 17       # 17..32  (16 steps of neutral gray over TD_PANEL, <= 0.90 g)
TD_RAMP_MID = 33           # 33..48  (16 steps over TD_PANEL, 0.90..1.00 g midpoint)
TD_RAMP_GREEN = 49         # 49..64  (16 steps over TD_PANEL)
TD_RAMP_RING = 65          # 65..80  (16 steps over TD_PANEL, major ring AA)
TD_RAMP_NEEDLE = 81        # 81..96  (16 steps over TD_PANEL, needle AA)
TD_RAMP_MINOR = 97         # 97..112 (16 steps over TD_PANEL, minor ring / crosshair AA)
TD_RAMP_BG_BORDER = 113    # 113..128 (16 steps of border over TD_BG)
TD_RAMP_PANEL_BORDER = 129 # 129..144 (16 steps of border over TD_PANEL)
# 145..240: Screen::ink(band, shade) = 145 + 16*band + (shade - 1) for band 0..5, shade 1..16!
TD_RAMP_BADGE_TEXT = 241   # 241..255 (15 steps of muted text over TD_BADGE_BG)


def _blend(bg, fg, alpha):
    return tuple(round(bg[c] * (1.0 - alpha) + fg[c] * alpha) for c in range(3))


def build_palette(tokens):
    c = tokens["colors"]
    st = c["states"]
    zbg = c["zoneBackgrounds"]
    struct = c["structural"]
    rings = c["gMeterRings"]

    bg = trackday_tokens.parse_rgb(c["bg"])
    panel = trackday_tokens.parse_rgb(c["panel"])
    badge_bg = trackday_tokens.parse_rgb(c["badgeBg"])
    border = trackday_tokens.parse_rgb(c["border"])
    text = trackday_tokens.parse_rgb(c["text"])
    white = trackday_tokens.parse_rgb(c["white"])
    muted = trackday_tokens.parse_rgb(c["muted"])
    track = trackday_tokens.parse_rgb(c["track"])
    muted_track = trackday_tokens.parse_rgb(c["mutedTrack"])
    ring_major = trackday_tokens.parse_rgb(rings["major1p0"])
    ring_minor = trackday_tokens.parse_rgb(struct["ringMinor"])
    crosshair = trackday_tokens.parse_rgb(struct["crosshair"])
    cold = trackday_tokens.parse_rgb(st["cold"])
    operating = trackday_tokens.parse_rgb(st["operating"])
    warn = trackday_tokens.parse_rgb(st["warn"])
    critical = trackday_tokens.parse_rgb(st["critical"])
    z_cold = trackday_tokens.parse_rgb(zbg["cold"])
    z_op = trackday_tokens.parse_rgb(zbg["operating"])
    z_warn = trackday_tokens.parse_rgb(zbg["warn"])
    z_crit = trackday_tokens.parse_rgb(zbg["critical"])
    needle = trackday_tokens.parse_rgb(c["optionalNeedle"]["analogRect"])
    mid_g = _blend(muted, operating, 0.5)
    notice_bg = (6, 13, 17)

    entries = [(0, 0, 0)] * 256
    exact = {
        TD_BG: bg,
        TD_PANEL: panel,
        TD_BADGE_BG: badge_bg,
        TD_BORDER: border,
        TD_WHITE: white,
        TD_TRACK: track,
        TD_MUTED_TRACK: muted_track,
        TD_RING_MAJOR: ring_major,
        TD_RING_MINOR: ring_minor,
        TD_CROSSHAIR: crosshair,
        TD_ZONE_COLD: z_cold,
        TD_ZONE_OPERATING: z_op,
        TD_ZONE_WARN: z_warn,
        TD_ZONE_CRITICAL: z_crit,
        TD_NEEDLE: needle,
        TD_NOTICE_BG: notice_bg,
    }
    for idx, rgb in exact.items():
        entries[idx] = rgb

    def fill_ramp(base_idx, over_rgb, target_rgb, count=16):
        for step in range(1, count + 1):
            entries[base_idx + step - 1] = _blend(over_rgb, target_rgb, step / float(count))

    fill_ramp(TD_RAMP_NEUTRAL, panel, muted)
    fill_ramp(TD_RAMP_MID, panel, mid_g)
    fill_ramp(TD_RAMP_GREEN, panel, operating)
    fill_ramp(TD_RAMP_RING, panel, ring_major)
    fill_ramp(TD_RAMP_NEEDLE, panel, needle)
    fill_ramp(TD_RAMP_MINOR, panel, ring_minor)
    fill_ramp(TD_RAMP_BG_BORDER, bg, border)
    fill_ramp(TD_RAMP_PANEL_BORDER, panel, border)

    # Screen::ink(band, shade) at 145..240: blended over TD_PANEL so runtime
    # Screen::label() renders anti-aliased glyphs cleanly without dark halos.
    ink_targets = (muted, cold, operating, warn, critical, text)
    for band, fg in enumerate(ink_targets):
        fill_ramp(145 + 16 * band, panel, fg, 16)
    # Screen::render() uses ink(0, 1) (index 145) for the top 19 px ENET outage bar.
    entries[145] = notice_bg

    fill_ramp(TD_RAMP_BADGE_TEXT, badge_bg, muted, 15)

    flat = bytearray()
    for r, g, b in entries:
        flat.extend((r, g, b))
    assert len(flat) == 768
    return bytes(flat)


def draw_backplate(fonts, tokens):
    c = tokens["colors"]
    bg = trackday_tokens.parse_rgb(c["bg"])
    panel = trackday_tokens.parse_rgb(c["panel"])
    border = trackday_tokens.parse_rgb(c["border"])
    muted = trackday_tokens.parse_rgb(c["muted"])
    border_w = int(tokens["display"]["normalBorderPx"])

    # Supersample 2x for clean rounded-card corners, then quantize onto trackdayPalette.
    scale = 2
    big = Image.new("RGB", (W * scale, H * scale), bg)
    db = ImageDraw.Draw(big)

    cards = [
        (G_CARD_X, G_CARD_Y, G_CARD_W, G_CARD_H),
        (VITAL_COL1_X, VITAL_ROW1_Y, VITAL_W, VITAL_H),
        (VITAL_COL2_X, VITAL_ROW1_Y, VITAL_W, VITAL_H),
        (VITAL_COL1_X, VITAL_ROW2_Y, VITAL_W, VITAL_H),
        (VITAL_COL2_X, VITAL_ROW2_Y, VITAL_W, VITAL_H),
    ]
    for x, y, w, h in cards:
        box = (x * scale, y * scale, (x + w - 1) * scale + 1, (y + h - 1) * scale + 1)
        db.rounded_rectangle(box, radius=CARD_RADIUS * scale, fill=panel,
                             outline=border, width=border_w * scale)
    im = big.resize((W, H), Image.Resampling.LANCZOS)

    d = ImageDraw.Draw(im)
    # 20 px Segoe UI Bold gives an exact 14 px body cap height (15.1 px on 1280x480 panel),
    # meeting MIL-STD-1472H 2.9 mrad (15 px) minimum at 800 mm.
    bold20 = ImageFont.truetype(str(fonts / "segoeuib.ttf"), 20)

    # Bottom G-card readout strip divider & fixed column headers (LAT / LONG / TOTAL).
    d.line((G_LAT_X, G_DIVIDER_Y, G_TOTAL_X, G_DIVIDER_Y), fill=border, width=1)
    d.text((G_LAT_X, G_READOUT_LABEL_Y + 15), "LAT", font=bold20, fill=muted, anchor="ls")
    d.text((G_LONG_X, G_READOUT_LABEL_Y + 15), "LONG", font=bold20, fill=muted, anchor="ms")
    d.text((G_TOTAL_X, G_READOUT_LABEL_Y + 15), "TOTAL", font=bold20, fill=muted, anchor="rs")

    # 2x2 vital card titles (no raw hex DIDs on driving display).
    # Oil Pressure sits top-left right beside the G-meter (alertPolicy.priorityOrder #1).
    titles = (
        (VITAL_COL1_X, VITAL_ROW1_Y, "OIL PRESSURE"),
        (VITAL_COL2_X, VITAL_ROW1_Y, "OIL TEMP"),
        (VITAL_COL1_X, VITAL_ROW2_Y, "COOLANT TEMP"),
        (VITAL_COL2_X, VITAL_ROW2_Y, "TRANS TEMP"),
    )
    for cx, cy, title in titles:
        d.text((cx + 14, cy + 26), title, font=bold20, fill=muted, anchor="ls")

    ART.mkdir(parents=True, exist_ok=True)
    png_path = ART / "page-trackday.png"
    im.save(png_path)
    return im, png_path


def quantize_to_palette(im, palette_bytes):
    # Map every RGB pixel to the nearest non-zero entry (1..255) in trackdayPalette.
    ref = Image.new("P", (1, 1))
    # Put entry 1's color into slot 0 of the quantization reference so index 0 is never chosen.
    safe_pal = bytearray(palette_bytes)
    safe_pal[0:3] = safe_pal[3:6]
    ref.putpalette(bytes(safe_pal))
    indices = im.quantize(palette=ref, dither=Image.Dither.NONE).tobytes()
    remap = bytes([TD_BG] + list(range(1, 256)))
    mapped = indices.translate(remap)
    assert 0 not in mapped
    return mapped


def _c_array(name, data):
    rows = [",".join(map(str, data[i:i + 64])) for i in range(0, len(data), 64)]
    return f"static const unsigned char {name}[]={{\n" + ",\n".join(rows) + "\n};\n"


def export(fonts, out_path=DEFAULT_OUT):
    tokens = trackday_tokens.load_and_validate()
    pal = build_palette(tokens)
    im, _ = draw_backplate(fonts, tokens)
    indices = quantize_to_palette(im, pal)
    compressed = zlib.compress(indices, 9)

    code = [
        "// Generated from trackday_tokens.json by trackday_art.py. Do not edit by hand.",
        _c_array("trackdayPalette", pal).rstrip(),
        _c_array("trackdayBackground", compressed).rstrip(),
        "static const Backplate trackdayBackplate={trackdayBackground,sizeof trackdayBackground};",
        f"enum {{ TD_BG={TD_BG}, TD_PANEL={TD_PANEL}, TD_BADGE_BG={TD_BADGE_BG}, TD_BORDER={TD_BORDER}, "
        f"TD_WHITE={TD_WHITE}, TD_TRACK={TD_TRACK}, TD_MUTED_TRACK={TD_MUTED_TRACK}, "
        f"TD_RING_MAJOR={TD_RING_MAJOR}, TD_RING_MINOR={TD_RING_MINOR}, TD_CROSSHAIR={TD_CROSSHAIR}, "
        f"TD_ZONE_COLD={TD_ZONE_COLD}, TD_ZONE_OPERATING={TD_ZONE_OPERATING}, "
        f"TD_ZONE_WARN={TD_ZONE_WARN}, TD_ZONE_CRITICAL={TD_ZONE_CRITICAL}, "
        f"TD_NEEDLE={TD_NEEDLE}, TD_NOTICE_BG={TD_NOTICE_BG} }};",
        f"enum {{ TD_RAMP_NEUTRAL={TD_RAMP_NEUTRAL}, TD_RAMP_MID={TD_RAMP_MID}, TD_RAMP_GREEN={TD_RAMP_GREEN}, "
        f"TD_RAMP_RING={TD_RAMP_RING}, TD_RAMP_NEEDLE={TD_RAMP_NEEDLE}, TD_RAMP_MINOR={TD_RAMP_MINOR}, "
        f"TD_RAMP_BG_BORDER={TD_RAMP_BG_BORDER}, TD_RAMP_PANEL_BORDER={TD_RAMP_PANEL_BORDER}, "
        f"TD_RAMP_BADGE_TEXT={TD_RAMP_BADGE_TEXT} }};",
        f"enum {{ TD_G_CARD_X={G_CARD_X}, TD_G_CARD_Y={G_CARD_Y}, TD_G_CARD_W={G_CARD_W}, TD_G_CARD_H={G_CARD_H}, "
        f"TD_G_CENTER_X={G_CENTER_X}, TD_G_CENTER_Y={G_CENTER_Y}, TD_G_RADIUS={G_RADIUS}, "
        f"TD_G_DIVIDER_Y={G_DIVIDER_Y}, TD_G_READOUT_LABEL_Y={G_READOUT_LABEL_Y}, TD_G_READOUT_VAL_Y={G_READOUT_VAL_Y}, "
        f"TD_G_LAT_X={G_LAT_X}, TD_G_LONG_X={G_LONG_X}, TD_G_TOTAL_X={G_TOTAL_X} }};",
        f"enum {{ TD_VITAL_COL1_X={VITAL_COL1_X}, TD_VITAL_COL2_X={VITAL_COL2_X}, "
        f"TD_VITAL_ROW1_Y={VITAL_ROW1_Y}, TD_VITAL_ROW2_Y={VITAL_ROW2_Y}, "
        f"TD_VITAL_W={VITAL_W}, TD_VITAL_H={VITAL_H}, "
        f"TD_VITAL_BAR_DX={VITAL_BAR_DX}, TD_VITAL_BAR_DY={VITAL_BAR_DY}, "
        f"TD_VITAL_BAR_W={VITAL_BAR_W}, TD_VITAL_BAR_H={VITAL_BAR_H}, "
        f"TD_VITAL_HERO_DY={VITAL_HERO_DY}, TD_VITAL_SCALE_DY={VITAL_SCALE_DY}, "
        f"TD_VITAL_CAPTION_DY={VITAL_CAPTION_DY}, TD_CARD_RADIUS={CARD_RADIUS} }};",
        "",
    ]
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes("\n".join(code).encode("ascii"))
    return out_path


def main():
    p = argparse.ArgumentParser()
    windows_fonts = (Path("C:/Windows/Fonts"), Path("/mnt/c/Windows/Fonts"))
    p.add_argument("--fonts", type=Path, default=next((d for d in windows_fonts if d.is_dir()), Path(".")),
                   help="directory with segoeuib.ttf")
    p.add_argument("--out", type=Path, default=DEFAULT_OUT)
    args = p.parse_args()
    print("wrote:", export(args.fonts, args.out))


if __name__ == "__main__":
    main()
