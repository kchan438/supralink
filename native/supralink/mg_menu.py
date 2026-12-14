"""Generate Options > MG Flasher controls (mg_view.h).

The MG Flasher page shares the MHD+ tab and its touch tiles (mhd_menu.py); the
installer's tuning-suite file decides which suite they serve
(tuning_option.h). This menu follows iDriveDeck's MG Flasher menu
(manifests/MgFlasher.xml): Refresh current settings with the status line, the
DME profile, then one submenu per setting with the original choices and its
own status line. Radio indicators show the profile and the settings the worker
read or verified. Until the installer chooses MG Flasher the plugin takes the
row out of the Options list.
"""
from xml.etree import ElementTree as ET

ROW = "MG Flasher controls"
REFRESH = "Refresh current settings"
# The submenus in the original order: the button in the main state, the
# state's title and its choices (mgui::choices and the profiles of mg_view.h).
SUBMENUS = (
    ("DME profile for Custom Code 7.3–7.3.4", "DME profile",
     ("Gen 1 (A2L starts with R0 or R1)", "Gen 2 (A2L starts with R4 or F4)", "Disable live controls")),
    ("Switchable maps", "Switchable maps", tuple(f"Slot {n}" for n in range(5))),
    ("Burbles", "Burbles", ("OEM", "App Slider", "Level 1", "Level 2", "Level 3", "Off")),
    ("Max Cooling", "Max Cooling", ("Off", "On")),
    ("Antilag RPM", "Antilag RPM", tuple(f"{n * 100:,} RPM" for n in range(15, 61))),
    ("Exhaust flap", "Exhaust flap", ("OEM", "Closed", "Open")),
    ("Valet mode", "Valet mode", ("Off", "On")),
    ("Ethanol override", "Ethanol override", ("Off", "On")),
    ("Ethanol override value", "Ethanol override value", tuple(f"{n}%" for n in range(0, 101, 5))),
    ("Radiator flap (Gen 2)", "Radiator flap (Gen 2)", ("OEM", "Closed", "Open")),
)
ROW_ACTION, ROW_BUTTON = 4700, 4701
# The main state, then one state per submenu. A state S holds its label S+1
# with the Richtext model S+2. The main state opens submenu S with button S+3
# and its hmiAction S+4, and starts with the Refresh button.
MAIN, REFRESH_BUTTON = 4710, 4715
STATES = (4720, 4730, 4740, 4750, 4760, 4770, 4780, 4790, 4800, 4810)
# Request r (mgui order: 0 Refresh, 1-90 the settings, 91-93 the profiles) is
# raAction REQUESTS+r; from 1 on it has radiobutton RADIOS+r and model INDICATORS+r.
REQUESTS, RADIOS, INDICATORS = 4820, 4920, 5020
COMMANDS = 91


def request_numbers():
    """Each submenu's first request: the profiles come last, the settings from 1."""
    first, numbers = 1, []
    for _, _, choices in SUBMENUS[1:]:
        numbers.append(first)
        first += len(choices)
    assert first == COMMANDS
    return [COMMANDS] + numbers


def add_mg_controls(app):
    models, actions, states = app.find("models"), app.find("actions"), app.find("hmiStates")
    ET.SubElement(actions, "hmiAction", id=str(ROW_ACTION), target=str(MAIN))
    options = states.find("hmiState[@id='100']/optionComponents")
    ET.SubElement(options, "button", id=str(ROW_BUTTON), action=str(ROW_ACTION), text=ROW)
    main = ET.SubElement(states, "hmiState", id=str(MAIN), parentId="100", text="MG Flasher")
    main_items = ET.SubElement(main, "components")
    ET.SubElement(actions, "raAction", id=str(REQUESTS))
    ET.SubElement(main_items, "button", id=str(REFRESH_BUTTON), action=str(REQUESTS), text=REFRESH)
    ET.SubElement(models, "raDataModel", id=str(MAIN + 2), modelType="Richtext")
    ET.SubElement(main_items, "label", id=str(MAIN + 1), model=str(MAIN + 2))
    created = [main_items]
    for state_id, first, (button, title, choices) in zip(STATES, request_numbers(), SUBMENUS):
        ET.SubElement(actions, "hmiAction", id=str(state_id + 4), target=str(state_id))
        ET.SubElement(main_items, "button", id=str(state_id + 3), action=str(state_id + 4), text=button)
        state = ET.SubElement(states, "hmiState", id=str(state_id), parentId=str(MAIN), text=title)
        items = ET.SubElement(state, "components")
        ET.SubElement(models, "raDataModel", id=str(state_id + 2), modelType="Richtext")
        ET.SubElement(items, "label", id=str(state_id + 1), model=str(state_id + 2))
        for request, name in enumerate(choices, first):
            ET.SubElement(actions, "raAction", id=str(REQUESTS + request))
            ET.SubElement(models, "raBoolModel", id=str(INDICATORS + request))
            ET.SubElement(items, "radiobutton", id=str(RADIOS + request), model=str(INDICATORS + request),
                          action=str(REQUESTS + request), text=name)
        created.append(items)
    return created
