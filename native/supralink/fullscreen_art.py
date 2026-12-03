"""Share the dashboard image database and widget positions with QNX Screen."""
from copy import deepcopy
from io import BytesIO
from pathlib import Path
import sys
from xml.etree import ElementTree as ET
from zipfile import ZipFile
import zlib

from PIL import Image
from footer_layout import TAB_ACTIONS


def add_view(app):
    ET.SubElement(app.find("models"), "raBoolModel", id="153")
    actions = app.find("actions")
    actions.append(ET.Element("hmiAction", id="61", target="102"))
    actions.append(ET.Element("hmiAction", id="62", target="100"))
    states = app.find("hmiStates")
    events = ET.Element("events")
    app.insert(list(app).index(states), events)
    for first_event, first_button in ((2400, 2350), (2500, 350)):
        for page in range(len(TAB_ACTIONS)):
            ET.SubElement(events, "focusEvent", id=str(first_event + page), target=str(first_button + page))
    standard = states.find("hmiState[@id='100']")
    expanded = deepcopy(standard)
    expanded.attrib.update(id="102", parentId="100")
    for widget in expanded.findall("components/*"):
        widget.set("id", str(2000 + int(widget.get("id"))))
        # A press selects a tab. Initial focus on entry must preserve the page.
        widget.attrib.pop("selectAction", None)
        if widget.tag=="button":
            props={p.get("id"):p for p in widget.findall("properties/property")}
            for key,source,target,offset in (("20",1172,1280,24),("21",446,480,13),
                                             ("9",1172,1280,0),("10",446,480,0)):
                prop=props[key]
                prop.set("value",str(round((int(prop.get("value"))-offset)*target/source)))
    for tab in standard.findall("components/button[@selectAction]"):
        tab.attrib.pop("selectAction")
    options = expanded.find("optionComponents")
    options.clear()
    ET.SubElement(options, "checkbox", id="2302", action="62", model="153", text="SupraLink on full screen")
    ET.SubElement(standard.find("optionComponents"), "checkbox", id="302",
                  action="61", model="153", text="SupraLink on full screen")
    states.append(expanded)


def build(payload, dest):
    tree = ET.parse(payload/"BoostDeck.xml")
    state = tree.find(".//hmiState[@id='100']")
    expanded = tree.find(".//hmiState[@id='102']")
    with dest.open("w") as out, ZipFile(payload/"BoostDeck_ALL_Images.zip") as images:
        specs = []
        offset = 0
        out.write("static const unsigned char packed[]={\n")
        for key in sorted(int(Path(n).stem) for n in images.namelist()):
            img = Image.open(BytesIO(images.read(f"{key}.png"))).convert("RGBA")
            data = zlib.compress(img.tobytes(), 6)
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
        for button in state.findall("components/button"):
            identifier = 2000 + int(button.get("id"))
            full_button = expanded.find(f"components/button[@id='{identifier}']")
            bounds = []
            for widget in (button, full_button):
                props = {p.get("id"): p.get("value") for p in widget.findall("properties/property")}
                bounds.append(",".join(props[key] for key in ("20","21","9","10")))
            out.write(f"{{{identifier},{{{bounds[0]}}},{{{bounds[1]}}}}},\n")
        out.write("};\n")


if __name__ == "__main__":
    build(Path(sys.argv[1]), Path(sys.argv[2]))
