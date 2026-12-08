"""Generate the Options > Color coding > Bar colors submenu (bar_colors.h)."""
from xml.etree import ElementTree as ET

# Order matches barcolors::Mode in bar_colors.h.
MODES = ("Fill", "All zones", "Active zone")
STATE, OPEN, BUTTON = 3970, 3971, 3972
RADIO, MODEL, ACTION = 3973, 3630, 3976


def add_bar_menu(app, parent):
    actions, models, states = (app.find(name) for name in ("actions", "models", "hmiStates"))
    ET.SubElement(actions, "hmiAction", id=str(OPEN), target=str(STATE))
    button = ET.SubElement(parent.find("components"), "button", id=str(BUTTON), action=str(OPEN), text="Bar colors")
    state = ET.SubElement(states, "hmiState", id=str(STATE), parentId=parent.get("id"), text="Bar colors")
    choices = ET.SubElement(state, "components")
    for i, name in enumerate(MODES):
        ET.SubElement(models, "raBoolModel", id=str(MODEL + i))
        ET.SubElement(actions, "raAction", id=str(ACTION + i))
        ET.SubElement(choices, "radiobutton", id=str(RADIO + i), model=str(MODEL + i),
                      action=str(ACTION + i), text=name)
    return button, choices
