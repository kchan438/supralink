"""Generate the Options > Peak markers checkbox (peak_markers.h)."""
from xml.etree import ElementTree as ET

CHECKBOX, MODEL, ACTION = 3983, 3635, 3984
NAME = "Peak markers"


def peak_checkbox(app):
    ET.SubElement(app.find("models"), "raBoolModel", id=str(MODEL))
    ET.SubElement(app.find("actions"), "raAction", id=str(ACTION))
    return ET.Element("checkbox", id=str(CHECKBOX), action=str(ACTION), model=str(MODEL), text=NAME)
