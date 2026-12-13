"""Generate Options > Developers options > Show head unit stats and the Head unit stats tab (head_unit_stats.h)."""
from xml.etree import ElementTree as ET

from footer_layout import BUTTON_GAP, BUTTON_WIDTH, STATS_ACTION, TAB_ACTIONS, button_left
from menu_help import add_help

CHECKBOX, MODEL, ACTION, HELP = 4470, 4471, 4472, 4480
NAME = "Show head unit stats"
DEVELOPERS = 4270   # Options > Developers options (resources.add_developer_menu)
# The tab is page 6, after the five dashboard tabs and MHD+ (page_list.h):
# button 356, focus event 2506 and rotary selection 2486 (fullscreen_art.add_view).
# Without MHD+ it takes the sixth position: images 52010-52015.
STATS_TAB = len(TAB_ACTIONS) + 1
BUTTON = 350 + STATS_TAB
FOOTER_IMAGES = 52010


def add_stats_tab(component, width):
    """The tab's button, hidden until the option shows it; placed for six tabs,
    which the plugin adjusts to the list it shows."""
    slot = len(TAB_ACTIONS)
    left = button_left(slot, slot + 1, width) - BUTTON_GAP // 2
    props = component("button", BUTTON, left, 400, BUTTON_WIDTH + BUTTON_GAP, 46,
                      action=str(STATS_ACTION), selectAction=str(STATS_ACTION), text=" ")
    ET.SubElement(props, "property", id="25", value="1")
    ET.SubElement(props, "property", id="3", value="false")


def add_stats_option(app):
    """The checkbox in Options > Developers options, right after Show STALE:
    the figures are for developers, not for everyday driving."""
    ET.SubElement(app.find("models"), "raBoolModel", id=str(MODEL))
    actions = app.find("actions")
    ET.SubElement(actions, "raAction", id=str(ACTION))
    ET.SubElement(actions, "raAction", id=str(STATS_ACTION))
    developers = app.find(f"hmiStates/hmiState[@id='{DEVELOPERS}']/components")
    checkbox = ET.Element("checkbox", id=str(CHECKBOX), action=str(ACTION), model=str(MODEL), text=NAME)
    stale = developers.find("checkbox[@text='Show STALE']")
    developers.insert(list(developers).index(stale) + 1, checkbox)
    add_help(app, checkbox, HELP, ("Add a page with", "CPU, memory, storage", "and network figures", "of the head unit."))
    return checkbox
