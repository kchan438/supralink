"""Generate the MHD+ tab and Options > MHD+ controls (mhd_view.h).

The page is for cars with an MHD flash. The Windows installer turns it on
with the word 1 in the tuning-suite file (tuning_option.h); until then the
plugin hides the tab and takes the Options row out of the list. With the
word 2 the tab serves Bootmod3 instead (bm3_menu.py).

The page adds no touch targets of its own: ID6 handles only 60 dashboard
components. Its seven tiles (mhd_art.TILES) reuse the seven Overview body
targets, which the plugin shows on both pages and moves onto the tile boxes
on this one (fullscreen_art tileBounds). They keep the native swipe gesture.
"""
from xml.etree import ElementTree as ET

from footer_layout import BUTTON_GAP, BUTTON_WIDTH, MHD_ACTION, TAB_ACTIONS, button_left

# Radiobutton names, in the order of mhdui::requests (mhd_view.h).
NAMES = ("Map 1", "Map 2", "Map 3", "Map 4", "Max Cooling off", "Max Cooling on",
         "Exhaust flap auto", "Exhaust flap open", "Exhaust flap closed")
ROW = "MHD+ controls"
# The tab follows the five dashboard tabs: page 5 (page_list.h), button 355,
# focus event 2505 and rotary selection 2485 (fullscreen_art.add_view).
MHD_PAGE = len(TAB_ACTIONS)
BUTTON = 350 + MHD_PAGE
STATE, ROW_BUTTON, ROW_ACTION, STATUS_MODEL, STATUS_LABEL = 3750, 3761, 3760, 3620, 3780
REQUESTS, INDICATORS, RADIOS = 3800, 3610, 3770
# The Overview body targets (resources.py) that serve as the tiles, in tile order.
BODY_TARGETS = 320


def add_mhd_tab(component, width):
    """The tab's button, hidden until the plugin finds the installer's choice;
    placed for six tabs, which the plugin adjusts to the list it shows."""
    left = button_left(MHD_PAGE, MHD_PAGE + 1, width) - BUTTON_GAP // 2
    props = component("button", BUTTON, left, 400, BUTTON_WIDTH + BUTTON_GAP, 46,
                      action=str(MHD_ACTION), selectAction=str(MHD_ACTION), text=" ")
    ET.SubElement(props, "property", id="25", value="1")
    ET.SubElement(props, "property", id="3", value="false")


def add_mhd_controls(app):
    """The controller path: Options > MHD+ controls with the status line and
    one radiobutton per request. Each indicator shows the last value the DME
    accepted in this session; MHD cannot report the active map."""
    models, actions = app.find("models"), app.find("actions")
    ET.SubElement(actions, "raAction", id=str(MHD_ACTION))
    for i in range(len(NAMES)):
        ET.SubElement(actions, "raAction", id=str(REQUESTS + i))
    ET.SubElement(actions, "hmiAction", id=str(ROW_ACTION), target=str(STATE))
    options = app.find("hmiStates/hmiState[@id='100']/optionComponents")
    ET.SubElement(options, "button", id=str(ROW_BUTTON), action=str(ROW_ACTION), text=ROW)
    state = ET.SubElement(app.find("hmiStates"), "hmiState", id=str(STATE), parentId="100", text=ROW)
    items = ET.SubElement(state, "components")
    ET.SubElement(models, "raDataModel", id=str(STATUS_MODEL), modelType="Richtext")
    ET.SubElement(items, "label", id=str(STATUS_LABEL), model=str(STATUS_MODEL))
    for i, name in enumerate(NAMES):
        ET.SubElement(models, "raBoolModel", id=str(INDICATORS + i))
        ET.SubElement(items, "radiobutton", id=str(RADIOS + i), model=str(INDICATORS + i),
                      action=str(REQUESTS + i), text=name)
    return state
