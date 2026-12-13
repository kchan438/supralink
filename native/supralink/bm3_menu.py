"""Generate Options > Bootmod3 controls (bm3_view.h).

The Bootmod3 page shares the MHD+ tab and its touch tiles (mhd_menu.py); the
installer's tuning-suite file decides which suite they serve
(tuning_option.h). This menu follows iDriveDeck's Bootmod3 Suite
(manifests/Bootmod3Suite.xml): the maps with their status line, then
Exhaust flap, Active Sound and Burbles, each with the original choices and its
own status line. Radio indicators show the map the DME reports and the last
request it accepted. Until the installer chooses Bootmod3 the plugin takes the
row out of the Options list.
"""
from xml.etree import ElementTree as ET

ROW = "Bootmod3 controls"
# The groups and their choices in bm3_view.h request order: the original
# menu texts, with the map buttons as radiobuttons.
GROUPS = (ROW, "Exhaust flap", "Active Sound", "Burbles")
CHOICES = (("Map 1", "Map 2", "Map 3", "Map 4"),
           ("OEM control", "Request open", "Request closed"),
           ("Off", "On"),
           ("Off", "Aggression 4", "Aggression 8", "Aggression 12"))
ROW_ACTION, ROW_BUTTON = 4500, 4501
# One state per group: the maps (opened from Options), then the three submenus.
# A state S holds its label S+1 with the Richtext model S+2. The maps state
# opens submenu S with button S+3 and its hmiAction S+4.
STATES = (4510, 4520, 4530, 4540)
REQUESTS, RADIOS, INDICATORS = 4560, 4580, 4600


def add_bm3_controls(app):
    models, actions, states = app.find("models"), app.find("actions"), app.find("hmiStates")
    ET.SubElement(actions, "hmiAction", id=str(ROW_ACTION), target=str(STATES[0]))
    options = states.find("hmiState[@id='100']/optionComponents")
    ET.SubElement(options, "button", id=str(ROW_BUTTON), action=str(ROW_ACTION), text=ROW)
    parents = (100, STATES[0], STATES[0], STATES[0])
    request = 0
    created = []
    for group, (state_id, parent, title) in enumerate(zip(STATES, parents, GROUPS)):
        state = ET.SubElement(states, "hmiState", id=str(state_id), parentId=str(parent), text=title)
        items = ET.SubElement(state, "components")
        ET.SubElement(models, "raDataModel", id=str(state_id + 2), modelType="Richtext")
        ET.SubElement(items, "label", id=str(state_id + 1), model=str(state_id + 2))
        for name in CHOICES[group]:
            ET.SubElement(actions, "raAction", id=str(REQUESTS + request))
            ET.SubElement(models, "raBoolModel", id=str(INDICATORS + request))
            ET.SubElement(items, "radiobutton", id=str(RADIOS + request), model=str(INDICATORS + request),
                          action=str(REQUESTS + request), text=name)
            request += 1
        created.append(items)
    for sub, title in zip(STATES[1:], GROUPS[1:]):
        ET.SubElement(actions, "hmiAction", id=str(sub + 4), target=str(sub))
        ET.SubElement(created[0], "button", id=str(sub + 3), action=str(sub + 4), text=title)
    return created
