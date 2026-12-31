"""Build the display options for the native RHMI dashboard."""
from xml.etree import ElementTree as ET

from bar_menu import add_bar_menu
from peak_menu import peak_checkbox
from menu_help import add_help
from trackday_menu import add_trackday_menu
from value_menu import add_value_checkbox


def add_font_menu(app, home):
    actions, models = app.find("actions"), app.find("models")
    button = ET.Element("button", id="5801", action="5802", text="Fonts")
    ET.SubElement(actions, "hmiAction", id="5802", target="5800")
    state = ET.SubElement(app.find("hmiStates"), "hmiState", id="5800", parentId=home.get("id"), text="Fonts")
    choices = ET.SubElement(state, "components")
    add_help(app, button, 5810, ("Choose the dashboard", "font."))
    for i, name in enumerate(("Standard", "GT7 Bold")):
        ET.SubElement(models, "raBoolModel", id=str(5807 + i))
        ET.SubElement(actions, "raAction", id=str(5805 + i))
        ET.SubElement(choices, "radiobutton", id=str(5803 + i), model=str(5807 + i),
                      action=str(5805 + i), text=name)
    add_help(app, choices[0], 5820, ("Use the original", "dashboard font."))
    add_help(app, choices[1], 5830, ("Use GT7-inspired", "bold numerals."))
    return button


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

    options[insert_at:insert_at] = [group, peak_checkbox(app), add_font_menu(app, home), add_trackday_menu(app)]
