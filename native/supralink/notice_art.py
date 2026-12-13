"""Generate artwork/page-9.png, the notice that SupraLink is free.

The plugin shows it over the dashboard pages in the first head unit starts in
which the owner opens the dashboard (free_notice.h). It is one card in the
boxed look of the other pages, edged in the amber of the installer's notice,
with a QR code that opens SupraLink's GitHub page on a phone. The whole notice
is the backplate: the renderer (topic_screen.h) draws nothing over it.

Usage (Python with Pillow):  python3 notice_art.py [--fonts DIR]
"""
import argparse
from pathlib import Path

HERE = Path(__file__).resolve().parent
ART = HERE / "artwork"
W, H = 1172, 400
FILL, INK, WHITE = (1, 3, 3), (183, 202, 217), (250, 250, 250)
AMBER, BLUE, BUTTON = (255, 176, 32), (0, 169, 250), (23, 83, 99)
CARD = (12, 8, 1160, 392)
LEFT = 44
# The QR code for QR_URL as libqrencode 4.1.1 makes it in 8-bit mode at error
# correction level M (qrencode -8 -l M): version 3, 29 x 29 modules, '#' dark.
# It is drawn dark on light with the standard quiet zone of four modules.
QR_URL = "https://github.com/kchan438/supralink"
QR = (
    "#######.####.#..#.###.#######",
    "#.....#.#.#####..#..#.#.....#",
    "#.###.#...##.###..##..#.###.#",
    "#.###.#.#.###....#.#..#.###.#",
    "#.###.#...##.####..#..#.###.#",
    "#.....#..#.#..#..####.#.....#",
    "#######.#.#.#.#.#.#.#.#######",
    "........#.#..##..#.##........",
    "#.##.###.....#####.#..#..#.##",
    ".....#.#.###....#..##.###...#",
    "#..##.#####...#..##..#.#..##.",
    "##..#.......###......##.#...#",
    ".#..#.###.##.....###.....##..",
    "....##.#.#.#.#.#####..#...###",
    "....###.#.##..#..#.##.#...###",
    "#..#...#.#...#.#...######..#.",
    ".#..###.##.##......##...##.#.",
    "..####.#####.#.#.##....#.###.",
    "#..##.#.##..#..#..#.#.###.#..",
    "...###....#....#.#....###.#..",
    ".##..##.##...#...#..#######..",
    "........#.#####.###.#...#####",
    "#######.#..###....###.#.##.#.",
    "#.....#.#...#...#.#.#...##.##",
    "#.###.#...##..####..#####.#..",
    "#.###.#.#..#..######.#.###..#",
    "#.###.#.#.#.##...#..#..#..#.#",
    "#.....#..#.#.####...##.#.#.#.",
    "#######.##.##...#.#####....#.",
)
QR_MODULE, QR_QUIET = 6, 4
QR_SIDE = (len(QR) + 2 * QR_QUIET) * QR_MODULE
QR_TILE = (919, 26, 919 + QR_SIDE, 26 + QR_SIDE)
QR_CAPTION = 280
GOT_IT = (938, 318, 1122, 366)
# Each line is (baseline, face, size, segments); a segment is (text, colour).
LINES = (
    (56, "bold", 34, (("SupraLink is free", AMBER),)),
    (100, "regular", 22, (("SupraLink costs nothing. Get it from ", WHITE),
                          ("github.com/kchan438/supralink", BLUE), (".", WHITE))),
    (130, "regular", 22, (("To install it, you only need a laptop and an ENET cable (OBD to Ethernet).", WHITE),)),
    (184, "bold", 26, (("If someone sold you SupraLink, you were scammed.", WHITE),)),
    (218, "regular", 22, (("Ask the seller for your money back, and report them to ", WHITE),
                          ("supralinkgithub@gmail.com", BLUE), (".", WHITE))),
    (248, "regular", 22, (("Please say where you bought it and how much you paid.", WHITE),)),
    (300, "regular", 22, (("Get SupraLink and its updates only from GitHub.", INK),)),
    (330, "regular", 22, (("Copies from anywhere else may have been changed.", INK),)),
    # free_notice.h shows it in SHOWS head unit starts, at the first opening in each.
    (360, "regular", 22, (("This notice appears the first three times you start the car and open SupraLink.", INK),)),
)
FACES = {"bold": "segoeuib.ttf", "regular": "segoeui.ttf"}


def text(line):
    return "".join(segment for segment, _ in line[3])


def draw(fonts):
    from PIL import Image, ImageDraw, ImageFont
    face = lambda name, size: ImageFont.truetype(str(fonts / FACES[name]), size)
    im = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle(CARD, radius=12, fill=FILL, outline=AMBER, width=2)
    for baseline, name, size, segments in LINES:
        font, x = face(name, size), LEFT
        for segment, colour in segments:
            d.text((x, baseline), segment, font=font, fill=colour, anchor="ls")
            x += font.getlength(segment)
        # Every line ends before the QR code and the button beside it.
        right = min(QR_TILE[0], GOT_IT[0]) - 24
        assert x <= right, (text((baseline, name, size, segments)), x, right)
    d.rounded_rectangle(QR_TILE, radius=8, fill=WHITE)
    for row, modules in enumerate(QR):
        for column, module in enumerate(modules):
            if module == "#":
                x = QR_TILE[0] + (QR_QUIET + column) * QR_MODULE
                y = QR_TILE[1] + (QR_QUIET + row) * QR_MODULE
                d.rectangle((x, y, x + QR_MODULE - 1, y + QR_MODULE - 1), fill=(0, 0, 0))
    d.text(((QR_TILE[0] + QR_TILE[2]) / 2, QR_CAPTION), "Scan to open GitHub",
           font=face("regular", 20), fill=INK, anchor="ms")
    d.rounded_rectangle(GOT_IT, radius=10, fill=BUTTON)
    d.text(((GOT_IT[0] + GOT_IT[2]) / 2, (GOT_IT[1] + GOT_IT[3]) / 2), "Got it",
           font=face("bold", 22), fill=WHITE, anchor="mm")
    out = ART / "page-9.png"
    im.save(out)
    return out


def main():
    p = argparse.ArgumentParser()
    windows_fonts = (Path("C:/Windows/Fonts"), Path("/mnt/c/Windows/Fonts"))
    p.add_argument("--fonts", type=Path, default=next((d for d in windows_fonts if d.is_dir()), Path(".")),
                   help="directory with segoeui.ttf and segoeuib.ttf")
    args = p.parse_args()
    print("wrote:", draw(args.fonts))


if __name__ == "__main__":
    main()
