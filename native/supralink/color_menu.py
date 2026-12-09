"""Build the display options for the native RHMI dashboard."""
from xml.etree import ElementTree as ET

from bar_menu import add_bar_menu
from peak_menu import peak_checkbox
from menu_help import add_help
from value_menu import add_value_checkbox


def add_display_options(app):
    states = app.find("hmiStates")
    home = states.find("hmiState[@id='100']")
    options = home.find("optionComponents")
    units = options.find("button[@text='Units']")
    insert_at = list(options).index(units) + 1

    colors = ET.SubElement(states, "hmiState", id="3985", parentId=home.get("id"), text="Color coding")
    children = ET.SubElement(colors, "components")
    ET.SubElement(app.find("actions"), "hmiAction", id="3986", target=colors.get("id"))
    group = ET.Element("button", id="3987", action="3986", text="Color coding")
    colored = add_value_checkbox(app, children, "Colored values")
    bars, radios = add_bar_menu(app, colors)

    # The Options overlay can omit previews. Repeat the introduction in its
    # two child previews. Each ten-ID block fits the model, state and four labels.
    intro = ("Set the colors for", "readings and bars.")
    add_help(app, group, 4200, intro)
    add_help(app, colored, 4210, intro + ("Color values and", "peaks by severity."))
    add_help(app, bars, 4220, intro + ("Choose how bars show", "temperature zones."))
    add_help(app, radios[0], 4230, ("Fill to the reading", "in its zone color."))
    add_help(app, radios[1], 4240, ("Show all zone colors", "with a white tick", "at the reading."))
    add_help(app, radios[2], 4250, ("Light the active", "zone and dim the", "other zones."))

    options[insert_at:insert_at] = [group, peak_checkbox(app)]
