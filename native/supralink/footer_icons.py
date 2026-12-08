"""Draw SupraLink's own footer icons into artwork/footer-0..6.png.

The footers come from the approved Qt pages (prototype/export_native.py). Two
tab icons are drawn here instead, in the stroke weight and colours of the
others: the cylinder of Cylinder Ignition (a liner with spark plug, spark,
piston and connecting rod) and the engine control unit chip of MHD+. Every
footer shows every tab, so each icon goes into all seven footers, highlighted
in the footer of its own tab.

Usage (Python with Pillow):  python3 footer_icons.py
"""
from pathlib import Path

from PIL import Image, ImageDraw

from footer_layout import BUTTON_WIDTH, ICON_SIZE, TAB_ACTIONS, button_left

ART = Path(__file__).with_name("artwork")
WIDTH, ICON_TOP = 1172, 9
IDLE, SELECTED = (128, 149, 158, 255), (120, 223, 255, 255)
IGNITION_TAB, MHD_TAB = 4, 6


def _mask(draw, scale):
    """Draw on a large canvas and reduce it, for smooth edges at 28 px."""
    big = Image.new("L", (ICON_SIZE * scale, ICON_SIZE * scale), 0)
    draw(ImageDraw.Draw(big), scale)
    return big.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def _cylinder(d, s):
    def at(*xy):
        return [v * s for v in xy]
    # Liner with the head on top and the spark plug through it.
    d.line(at(6, 26.5, 6, 4.5, 22, 4.5, 22, 26.5), fill=255, width=2 * s, joint="curve")
    d.line(at(14, 0.8, 14, 4.5), fill=255, width=2 * s)
    # Spark in the combustion chamber.
    bolt_w, bolt_h = 6.2, 8.4
    x, y, kx, ky = 14 - bolt_w / 2, 6.2, bolt_w / 4.4, bolt_h / 7.4
    bolt = ((2.6, 0), (0, 4), (2.2, 4), (1.2, 7.4), (4.4, 2.8), (2.3, 2.8), (3.6, 0))
    d.polygon([((x + a * kx) * s, (y + b * ky) * s) for a, b in bolt], fill=255)
    # Piston with a ring groove, and the connecting rod.
    top = 15.4
    d.rectangle(at(8.8, top, 19.2, top + 6), fill=255)
    d.line(at(8.8, top + 2.1, 19.2, top + 2.1), fill=0, width=s)
    d.line(at(14, top + 5.5, 14, 27.5), fill=255, width=2 * s)


def _chip(d, s):
    d.rounded_rectangle((7 * s, 7 * s, 21 * s, 21 * s), radius=2 * s, outline=255, width=2 * s)
    d.rectangle((11 * s, 11 * s, 17 * s, 17 * s), fill=255)
    for p in (10, 14, 18):
        d.line((2 * s, p * s, 7 * s, p * s), fill=255, width=2 * s)
        d.line((21 * s, p * s, 26 * s, p * s), fill=255, width=2 * s)
        d.line((p * s, 2 * s, p * s, 7 * s), fill=255, width=2 * s)
        d.line((p * s, 21 * s, p * s, 26 * s), fill=255, width=2 * s)


ICONS = {IGNITION_TAB: (_cylinder, 8), MHD_TAB: (_chip, 4)}


def icon_left(tab):
    return button_left(tab, len(TAB_ACTIONS), WIDTH) + (BUTTON_WIDTH - ICON_SIZE) // 2


def draw_icons(footer, page):
    """Replace the generated icons in the footer image of one page."""
    for tab, (shape, scale) in ICONS.items():
        left = icon_left(tab)
        # The tab's background: the highlight fill on its own page, else the bar.
        ground = footer.getpixel((left + ICON_SIZE // 2, 7) if tab == page else (left - 30, ICON_TOP + 14))
        ImageDraw.Draw(footer).rectangle((left - 1, ICON_TOP - 1, left + ICON_SIZE, ICON_TOP + ICON_SIZE), fill=ground)
        glyph = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), SELECTED if tab == page else IDLE)
        glyph.putalpha(_mask(shape, scale))
        footer.alpha_composite(glyph, (left, ICON_TOP))
    return footer


def main():
    for page in range(len(TAB_ACTIONS)):
        path = ART / f"footer-{page}.png"
        draw_icons(Image.open(path).convert("RGBA"), page).save(path)


if __name__ == "__main__":
    main()
