"""Generate the Options > Peak markers checkbox (peak_markers.h)."""
from xml.etree import ElementTree as ET

CHECKBOX, MODEL, ACTION = 3983, 3635, 3984
NAME = "Peak markers"


def add_peak_checkbox(app):
    actions, models = app.find("actions"), app.find("models")
    options = app.find("hmiStates/hmiState[@id='100']/optionComponents")
    # With the other display options: below Colored values, else Bar colors, else Units.
    for text in ("Colored values", "Bar colors", "Units"):
        anchor = options.find(f"*[@text='{text}']")
        if anchor is not None:
            break
    at = list(options).index(anchor) + 1 if anchor is not None else len(options)
    ET.SubElement(models, "raBoolModel", id=str(MODEL))
    ET.SubElement(actions, "raAction", id=str(ACTION))
    options.insert(at, ET.Element("checkbox", id=str(CHECKBOX), action=str(ACTION),
                                  model=str(MODEL), text=NAME))
