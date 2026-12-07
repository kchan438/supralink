"""Generate the Options > Show STALE and Colored values checkboxes (value_display.h)."""
from xml.etree import ElementTree as ET

# Order matches the flags in value_display.h: ShowStale, then ColoredValues.
CHECKBOXES = ("Show STALE", "Colored values")
CHECKBOX, MODEL, ACTION = 3979, 3633, 3981


def add_value_checkboxes(app):
    actions, models = app.find("actions"), app.find("models")
    options = app.find("hmiStates/hmiState[@id='100']/optionComponents")
    # Directly below Bar colors, or Units without it: all of them change how values look.
    anchor = options.find("button[@text='Bar colors']")
    if anchor is None:
        anchor = options.find("button[@text='Units']")
    at = list(options).index(anchor) + 1 if anchor is not None else len(options)
    for i, name in enumerate(CHECKBOXES):
        ET.SubElement(models, "raBoolModel", id=str(MODEL + i))
        ET.SubElement(actions, "raAction", id=str(ACTION + i))
        options.insert(at + i, ET.Element("checkbox", id=str(CHECKBOX + i), action=str(ACTION + i),
                                          model=str(MODEL + i), text=name))
