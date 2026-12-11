"""Generate artwork/page-5.png, the backplate of the optional Head unit stats page.

Five cards in the boxed look of the other pages: SYSTEM (CPU busy, memory used,
uptime), STORAGE (the volume holding SupraLink), GPU, SUPRALINK (the workers,
the shared HMI process and the dashboard's estimated share of it) and NETWORK
(interfaces, default route, ENET target, diagnostic link). The backplate holds
the cards, their titles, the row captions and the column heads in Segoe UI; the
renderer (stats_screen.h) draws the values and the two bars.

The geometry constants are shared with namespace topics::statspage in
stats_screen.h; test_stats_art.py checks that they agree.

Usage (Python with Pillow):  python3 stats_art.py [--fonts DIR]
"""
import argparse
from pathlib import Path

HERE = Path(__file__).resolve().parent
ART = HERE / "artwork"
W, H = 1172, 400
INK, FILL, EDGE, RULE = (183, 202, 217), (1, 3, 3), (23, 83, 99), (10, 30, 37)
SYSTEM, STORAGE, GPU = (12, 8, 580, 160), (12, 168, 580, 276), (12, 284, 580, 392)
SUPRALINK, NETWORK = (592, 8, 1160, 176), (592, 184, 1160, 392)
# Shared with stats_screen.h: value columns, bars and the top of each card's rows.
VALUE_X, VALUE_W, BAR_X, BAR_W, BAR_H = 200, 190, 400, 156, 14
VALUE_SIZE, ROW_PITCH, SYSTEM_TOP, STORAGE_TOP, GPU_TOP = 21, 34, 52, 212, 328
CPU_X, CPU_W, MEMORY_X, MEMORY_W = 830, 130, 980, 156
WORKER_TOP, WORKER_PITCH = 52, 30
NET_X, NET_W, NET_TOP, NET_PITCH = 790, 346, 228, 32
LABEL_X, TITLE_BASE, CAPTION_BASE = 24, 34, 19   # offsets inside a card or row
# The sampling status is drawn at runtime, right-aligned on the SYSTEM title line.
STATUS_RIGHT, STATUS_BASE = SYSTEM[2] - LABEL_X, SYSTEM[1] + TITLE_BASE
ROWS = {
    SYSTEM: (SYSTEM_TOP, ROW_PITCH, ("CPU busy", "Memory used", "Uptime")),
    STORAGE: (STORAGE_TOP, ROW_PITCH, ("Available", "Volume")),
    GPU: (GPU_TOP, ROW_PITCH, ("GPU busy",)),
    SUPRALINK: (WORKER_TOP, WORKER_PITCH, ("Collector", "Tire reader", "HMI, shared", "Dashboard impact")),
    NETWORK: (NET_TOP, NET_PITCH, ("Interfaces", "", "Default route", "ENET target", "Diagnostics")),
}
TITLES = {SYSTEM: "SYSTEM", STORAGE: "STORAGE", GPU: "GPU", SUPRALINK: "SUPRALINK", NETWORK: "NETWORK"}
# The first column of values in each card: captions must end before it.
VALUE_COLUMN = {SYSTEM: VALUE_X, STORAGE: VALUE_X, GPU: VALUE_X, SUPRALINK: CPU_X, NETWORK: NET_X}


def row_top(card, i):
    top, pitch, _ = ROWS[card]
    return top + pitch * i


def draw(fonts):
    from PIL import Image, ImageDraw, ImageFont
    bold = lambda size: ImageFont.truetype(str(fonts / "segoeuib.ttf"), size)
    light = lambda size: ImageFont.truetype(str(fonts / "segoeuisl.ttf"), size)
    im = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(im)
    for card, title in TITLES.items():
        d.rounded_rectangle(card, radius=12, fill=FILL, outline=EDGE, width=1)
        x0, right = card[0] + LABEL_X, card[2] - LABEL_X
        d.text((x0, card[1] + TITLE_BASE), title, font=bold(19), fill=INK, anchor="ls")
        _, _, captions = ROWS[card]
        for i, caption in enumerate(captions):
            y = row_top(card, i)
            if caption:
                d.text((x0, y + CAPTION_BASE), caption, font=bold(17), fill=INK, anchor="ls")
                assert x0 + bold(17).getlength(caption) < VALUE_COLUMN[card] - 8, caption
            if i and caption:   # a rule above each caption, as in G FORCES
                d.line((x0, y - 5, right, y - 5), fill=RULE)
    # Column heads of the SUPRALINK card and the measures they use.
    for x, text in ((CPU_X, "CPU, all cores"), (MEMORY_X, "Address space")):
        d.text((x, SUPRALINK[1] + TITLE_BASE), text, font=light(15), fill=INK, anchor="ls")
    d.text((GPU[0] + LABEL_X, GPU_TOP + ROW_PITCH + 18), "Needs a supported read-only counter",
           font=light(15), fill=INK, anchor="ls")
    out = ART / "page-5.png"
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
