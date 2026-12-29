"""Generate the Linux RHMI state and connector, independent of the QNX artwork."""
import io
import re
from pathlib import Path
import sys
from xml.etree import ElementTree as ET
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from PIL import Image, ImageDraw


def component(parent, kind, identifier, x, y, width, height, **attributes):
    item = ET.SubElement(parent, kind, id=str(identifier), **attributes)
    props = ET.SubElement(item, "properties")
    for key, value in ((20, x), (21, y), (9, width), (10, height)):
        ET.SubElement(props, "property", id=str(key), value=str(value))
    return props


def write_xml(root, path):
    ET.indent(root)
    ET.ElementTree(root).write(path, encoding="utf-8", xml_declaration=True)


def generate(out):
    out.mkdir(parents=True, exist_ok=True)
    gauge_file = Path(__file__).with_name("gauges.def")
    labels = [re.fullmatch(r'GAUGE\(\w+,\s*"([^"]+)",.*\)', line)[1]
              for line in gauge_file.read_text().splitlines() if line.startswith("GAUGE(")]
    if len(labels) != 9:
        raise ValueError("The 1280 x 480 state requires nine gauges")
    manifest = ET.parse(Path(__file__).parents[1] / "plugin/SupraLink.manifest")
    params = manifest.find("config/parameters")
    params.remove(params.find("WidgetDBFile"))
    write_xml(manifest.getroot(), out / "SupraLink.manifest")

    root = ET.Element("pluginApps")
    app = ET.SubElement(root, "pluginApp", applicationType="VehicleInformation",
                        applicationWeight="210", text="SupraLink")
    entry = ET.SubElement(app, "entryButton", id="1", action="10")
    ET.SubElement(ET.SubElement(entry, "properties"), "property", id="23", value="2")
    ET.SubElement(ET.SubElement(app, "actions"), "hmiAction", id="10", target="100")
    models = ET.SubElement(app, "models")
    ET.SubElement(models, "imageIdModel", id="65", imageId="58150")
    state = ET.SubElement(ET.SubElement(app, "hmiStates"), "hmiState", id="100", text="SupraLink")
    items = ET.SubElement(state, "components")
    props = component(items, "image", 200, 32, 14, 1160, 428, model="65")
    ET.SubElement(props, "property", id="2", value="false")
    ET.SubElement(props, "property", id="3", value="true")
    art = Image.new("RGB", (1160, 428), "#080e16")
    draw = ImageDraw.Draw(art)
    for i, label in enumerate(labels):
        x, y = i % 3 * 390, i // 3 * 146
        draw.rounded_rectangle((x, y, x+379, y+135), radius=9, fill="#122132", outline="#314056")
        draw.rectangle((x+1, y+16, x+4, y+119), fill=("#29b6fa", "#ffa744", "#50d8bb")[i//3])
        model = str(50+i)
        ET.SubElement(models, "raDataModel", id=model, modelType="Richtext")
        component(items, "label", 220+i, x+52, y+24, 346, 48, text=label)
        component(items, "label", 230+i, x+52, y+76, 346, 64, model=model)
    write_xml(root, out / "SupraLink.xml")
    image = io.BytesIO()
    art.save(image, format="PNG")
    with ZipFile(out / "SupraLink_ALL_Images.zip", "w") as archive:
        archive.writestr(ZipInfo("58150.png"), image.getvalue(), ZIP_DEFLATED)


if __name__ == "__main__":
    generate(Path(sys.argv[1]))
