"""Render dashboard navigation glyphs into every footer state."""
import argparse
from pathlib import Path
from tempfile import NamedTemporaryFile
from zipfile import ZipFile

from PIL import Image, ImageDraw

from footer_layout import BUTTON_WIDTH, ICON_SIZE, TAB_ACTIONS, button_left

ART = Path(__file__).with_name("artwork")
WIDTH, ICON_TOP = 1172, 9
IDLE, SELECTED = (128, 149, 158, 255), (120, 223, 255, 255)
IGNITION_TAB = 3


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


def _oil_cooling_mask():
    with Image.open(ART / "oil-cooling-mask.png") as icon:
        return icon.copy()


def _checkered_flag(d, s):
    """A compact checkered flag: tilted mast and 4x3 alternating squares."""
    def at(*xy):
        return [v * s for v in xy]
    d.line(at(6, 25.5, 6, 4.5), fill=255, width=2 * s)
    cell_w, cell_h = 4.2, 4.2
    x0, y0 = 7.4, 5.2
    for row in range(3):
        for col in range(4):
            if (row + col) % 2 == 0:
                ax, ay = x0 + col * cell_w, y0 + row * cell_h
                d.rectangle(at(ax, ay, ax + cell_w, ay + cell_h), fill=255)
            else:
                ax, ay = x0 + col * cell_w, y0 + row * cell_h
                d.rectangle(at(ax, ay, ax + cell_w, ay + cell_h), outline=255, width=max(1, s // 2))


def _intake_fuel_mask():
    with Image.open(ART / "intake-fuel" / "intake-fuel-mask.png") as icon:
        return icon.copy()


INTAKE_TAB = 2
TRACKDAY_TAB = 5
ICONS = {
    1: _oil_cooling_mask,
    INTAKE_TAB: _intake_fuel_mask,
    IGNITION_TAB: lambda: _mask(_cylinder, 8),
    TRACKDAY_TAB: lambda: _mask(_checkered_flag, 8),
}


def icon_left(tab):
    return button_left(tab, len(TAB_ACTIONS), WIDTH) + (BUTTON_WIDTH - ICON_SIZE) // 2


def draw_icons(footer, page):
    """Replace the generated icons in the footer image of one page."""
    for tab, get_mask in ICONS.items():
        left = icon_left(tab)
        # The tab's background: the highlight fill on its own page, else the bar.
        ground = footer.getpixel((left + ICON_SIZE // 2, 7) if tab == page else (left - 30, ICON_TOP + 14))
        ImageDraw.Draw(footer).rectangle((left - 1, ICON_TOP - 1, left + ICON_SIZE, ICON_TOP + ICON_SIZE), fill=ground)
        glyph = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), SELECTED if tab == page else IDLE)
        glyph.putalpha(get_mask())
        footer.alpha_composite(glyph, (left, ICON_TOP))
    return footer


def update_image_database(path):
    """Stage the current footer sprites into the fresh native payload."""
    footers = {f"{52000 + page}.png": (ART / f"footer-{page}.png").read_bytes()
               for page in range(len(TAB_ACTIONS))}
    with NamedTemporaryFile(dir=path.parent, delete=False) as temporary:
        staged = Path(temporary.name)
    try:
        with ZipFile(path) as source, ZipFile(staged, "w") as result:
            if not footers.keys() <= set(source.namelist()):
                raise ValueError("Dashboard image database is missing footer sprites")
            for entry in source.infolist():
                data = footers.get(entry.filename)
                result.writestr(entry, source.read(entry) if data is None else data)
        staged.replace(path)
    finally:
        staged.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--image-database", type=Path)
    args = parser.parse_args()
    if args.image_database:
        update_image_database(args.image_database)
        return
    for page in range(len(TAB_ACTIONS)):
        path = ART / f"footer-{page}.png"
        draw_icons(Image.open(path).convert("RGBA"), page).save(path)


if __name__ == "__main__":
    main()
