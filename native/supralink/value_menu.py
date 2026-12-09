"""Bind the two value-display checkboxes to the plugin's existing settings IDs."""
from xml.etree import ElementTree as ET

# Widget, boolean model and action IDs used by the installed RHMI plugin.
CONTROLS = {"Show STALE": ("3979", "3633", "3981"), "Colored values": ("3980", "3634", "3982")}


def add_value_checkbox(app, parent, name):
    widget, model, action = CONTROLS[name]
    ET.SubElement(app.find("models"), "raBoolModel", id=model)
    ET.SubElement(app.find("actions"), "raAction", id=action)
    return ET.SubElement(parent, "checkbox", id=widget, action=action, model=model, text=name)
