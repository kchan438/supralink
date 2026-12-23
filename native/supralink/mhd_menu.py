"""MHD+ controls from PR #58, in native request order (see tuning_menu.py)."""

from xml.etree import ElementTree as ET

from footer_layout import BUTTON_GAP, BUTTON_WIDTH, MHD_ACTION, TAB_ACTIONS, button_left

# Radiobutton names, in the order of mhdui::requests (mhd_view.h).
NAMES = ("Map 1", "Map 2", "Map 3", "Map 4", "Max Cooling off", "Max Cooling on",
         "Exhaust flap auto", "Exhaust flap open", "Exhaust flap closed")
ROW = "Maps"
# The tab follows the five dashboard tabs: page 5 (page_list.h), button 355,
# focus event 2505 and rotary selection 2485 (fullscreen_art.add_view).
MHD_PAGE = len(TAB_ACTIONS)
BUTTON = 350 + MHD_PAGE
STATE, ROW_BUTTON, ROW_ACTION, STATUS_MODEL, STATUS_LABEL = 3750, 3761, 3760, 3620, 3780
REQUESTS, INDICATORS, RADIOS = 3800, 3610, 3770
# The Overview body targets (resources.py) that serve as the tiles, in tile order.
BODY_TARGETS = 320


def add_mhd_tab(component, width):
    """The tab's button, hidden until a platform is selected;
    placed for six tabs, which the plugin adjusts to the list it shows."""
    left = button_left(MHD_PAGE, MHD_PAGE + 1, width) - BUTTON_GAP // 2
    props = component("button", BUTTON, left, 400, BUTTON_WIDTH + BUTTON_GAP, 46,
                      action=str(MHD_ACTION), selectAction=str(MHD_ACTION), text=" ")
    ET.SubElement(props, "property", id="25", value="1")
    ET.SubElement(props, "property", id="3", value="false")
