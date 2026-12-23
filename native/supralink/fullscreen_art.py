"""Share the dashboard image database and widget positions with QNX Screen."""
from io import BytesIO
from pathlib import Path
import struct
import sys
from xml.etree import ElementTree as ET
from zipfile import ZipFile
import zlib

from PIL import Image
from footer_layout import BUTTON_GAP, BUTTON_WIDTH, CONTENT_WIDTH, FOOTER_ACTIONS, TAB_ACTIONS, button_left
from swipe_widget import WIDGET_NAME
from notice_art import OK_BUTTON
from mhd_art import TILES
from mhd_menu import BODY_TARGETS


def add_view(app):
    ET.SubElement(app.find("models"), "raBoolModel", id="153")
    ET.SubElement(app.find("models"), "raPreviewModel", id="154", modelType="StatePreview", previewState="100")
    actions = app.find("actions")
    ET.SubElement(actions, "raAction", id="63")
    states = app.find("hmiStates")
    root = states.find("hmiState[@id='100']")
    events = ET.Element("events")
    app.insert(list(app).index(states), events)
    # T24081I hosts the dashboard's Options in native activity 2.
    ET.SubElement(app.find("models"), "raIntModel", id="4400", modelType="NativeStateID", value="2")
    ET.SubElement(events, "focusEvent", id="4401", targetModel="4400")
    for page in range(len(FOOTER_ACTIONS)):
        button = root.find(f"components/button[@id='{350 + page}']")
        selection = str(2480 + page)
        ET.SubElement(events, "focusEvent", id=str(2500 + page), target=button.get("id"))
        ET.SubElement(actions, "raAction", id=selection)
        button.set("selectAction", selection)
    ET.SubElement(root.find("optionComponents"), "checkbox", id="302", action="63",
                  model="153", text=f"{app.attrib['text']} on full screen")


def sprite_png(image):
    """Use a single IDAT with unfiltered RGBA rows, shared by RHMI and Screen."""
    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data
                + struct.pack(">I", zlib.crc32(kind + data)))

    stride = image.width * 4
    pixels = image.tobytes()
    rows = b"".join(b"\0" + pixels[i:i+stride] for i in range(0, len(pixels), stride))
    header = struct.pack(">IIBBBBB", image.width, image.height, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))


def build(payload, dest):
    tree = ET.parse(payload/"SupraLink.xml")
    state = tree.find(".//hmiState[@id='100']")
    with dest.open("w") as out, ZipFile(payload/"SupraLink_ALL_Images.zip") as images:
        specs = []
        offset = 0
        out.write("static const unsigned char packed[]={\n")
        for key in sorted(int(Path(n).stem) for n in images.namelist()):
            img = Image.open(BytesIO(images.read(f"{key}.png"))).convert("RGBA")
            data = sprite_png(img)
            specs.append((key, img.width, img.height, offset, len(data)))
            for i in range(0, len(data), 64):
                out.write(",".join(map(str, data[i:i+64])) + ",\n")
            offset += len(data)
        out.write("};\nstatic const Sprite sprites[]={\n")
        for spec in specs:
            out.write("{%d,%d,%d,%d,%d},\n" % spec)
        out.write("};\nstatic const Placement layout[]={\n")
        for img in state.findall("components/image"):
            props = {int(p.get("id")): int(p.get("value")) for p in
                     img.findall("properties/property") if p.get("id") in ("20","21")}
            out.write("{%s,%d,%d},\n" % (img.get("model"),props[20]-24,props[21]-13))
        out.write("};\n")
        out.write("static const ButtonBounds buttonBounds[]={\n")
        targets = state.findall("components/button") + state.findall(
            f"components/gauge[@widgetName='{WIDGET_NAME}']")
        for button in targets:
            props = {p.get("id"): int(p.get("value")) for p in button.findall("properties/property")
                     if p.get("id") in ("20", "21", "9", "10")}
            rect = tuple(props[key] for key in ("20", "21", "9", "10"))
            out.write("{%s,{%s},{%s}},\n" % (button.get("id"), *bounds(rect)))
        out.write("};\n")
        # Reuse the Overview tire target directly under the OK artwork.
        x0, y0, x1, y1 = OK_BUTTON
        rect = (x0 + 24, y0 + 13, x1 - x0, y1 - y0)
        out.write("static const ButtonBounds noticeOK={326,{%s},{%s}};\n" % tuple(bounds(rect)))
        # Footer tab bounds by list length (five dashboard tabs plus none, one
        # or both optional pages, page_list.h) and tab position, centred.
        base, most = len(TAB_ACTIONS), len(FOOTER_ACTIONS)
        out.write("static const ButtonBounds footerBounds[%d][%d]={\n" % (most - base + 1, most))
        for count in range(base, most + 1):
            rows = []
            for slot in range(most):
                left = button_left(min(slot, count - 1), count, CONTENT_WIDTH) - BUTTON_GAP // 2
                rect = (left + 24, 413, BUTTON_WIDTH + BUTTON_GAP, 46)
                rows.append("{0,{%s},{%s}}" % tuple(bounds(rect)))
            out.write("{" + ",".join(rows) + "},\n")
        out.write("};\n")
        # On the tuning page the Overview body targets cover its tiles (mhd_menu.py).
        out.write("static const ButtonBounds tileBounds[]={\n")
        for j, (x, y, w, h) in enumerate(TILES):
            out.write("{%d,{%s},{%s}},\n" % (BODY_TARGETS + j, *bounds((x + 24, y + 13, w, h))))
        out.write("};\n")


def bounds(rect):
    """Standard and fullscreen input bounds of a button as C initialisers."""
    x, y, w, h = rect
    # All RHMI targets use the logical ID6 canvas, including the body gauges.
    width, height, origin_x, origin_y = 1440, 540, 180, 62
    left, right = (round((edge-24)*width/1172)-origin_x for edge in (x, x+w))
    top, bottom = (round((edge-13)*height/446)-origin_y for edge in (y, y+h))
    full = (left, top, right-left, bottom-top)
    return (",".join(map(str, r)) for r in (rect, full))


if __name__ == "__main__":
    build(Path(sys.argv[1]), Path(sys.argv[2]))
