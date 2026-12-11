"""Generate Options > Shift lights > Shift points."""
from xml.etree import ElementTree as ET

from menu_help import add_help

# Order matches shiftpoints::Field in shift_points.h.
POINTS = ("Lights from", "Red from", "Flash from")
STATE, ROUTE, BUTTON, SUMMARY_LABEL, SUMMARY = 4440, 4441, 4442, 4443, 4444
GAUGE, GAUGE_MODEL, RESTORE_BUTTON, CHANGE, PRESS, RESTORE = 4445, 4448, 4451, 4452, 4455, 4458
HELP = 4460


def add_shift_points(app, menu):
    """Add Shift points below RPM shift lights: a summary line, one gauge per
    shift point and Restore defaults, as in Options > Warning limits."""
    actions, models, states = (app.find(name) for name in ("actions", "models", "hmiStates"))
    ET.SubElement(actions, "hmiAction", id=str(ROUTE), target=str(STATE))
    button = ET.Element("button", id=str(BUTTON), action=str(ROUTE), text="Shift points")
    menu.find("components").insert(1, button)
    add_help(app, button, HELP, ("Set where the lights", "start, turn all red", "and flash."))
    # Each gauge reports relative turns from its own midpoint; the summary line
    # shows the engine speed itself.
    for slot in range(len(POINTS)):
        ET.SubElement(models, "raGaugeModel", id=str(GAUGE_MODEL + slot), increment="1",
                      min="0", max="65534", value="32767")
        for base in (CHANGE, PRESS):
            ET.SubElement(actions, "raAction", id=str(base + slot))
    ET.SubElement(models, "raDataModel", id=str(SUMMARY), modelType="Richtext")
    ET.SubElement(actions, "raAction", id=str(RESTORE))
    state = ET.SubElement(states, "hmiState", id=str(STATE), parentId=menu.get("id"), text="Shift points")
    components = ET.SubElement(state, "components")
    ET.SubElement(components, "label", id=str(SUMMARY_LABEL), model=str(SUMMARY))
    for slot, title in enumerate(POINTS):
        ET.SubElement(components, "gauge", id=str(GAUGE + slot), text=title, model=str(GAUGE_MODEL + slot),
                      changeAction=str(CHANGE + slot), action=str(PRESS + slot))
    ET.SubElement(components, "button", id=str(RESTORE_BUTTON), action=str(RESTORE), text="Restore defaults")
