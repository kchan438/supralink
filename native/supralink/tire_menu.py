"""Generate the dashboard's native ID6 tire profile editors."""
from xml.etree import ElementTree as ET

from menu_help import add_help


def add_tire_menus(app):
    actions, models, states = (app.find(name) for name in ("actions", "models", "hmiStates"))
    # ID6 retains each gauge's own absolute thumb across Back. Give each native
    # control its own relative input; the summary displays the actual threshold.
    for slot in range(8):
        ET.SubElement(models, "raGaugeModel", id=str(4000 + slot), increment="1",
                      min="0", max="65534", value="32767")
        for base in (4020, 4040):
            ET.SubElement(actions, "raAction", id=str(base + slot))
    for index in range(5):
        ET.SubElement(actions, "raAction", id=str(3140 + index))
    for mode in range(3):
        ET.SubElement(models, "raBoolModel", id=str(3110 + mode))
    for summary in range(4):
        ET.SubElement(models, "raDataModel", id=str(3150 + summary), modelType="Richtext")

    dashboard, base = 100, 3200
    options = states.find(f"hmiState[@id='{dashboard}']/optionComponents")
    profile = ET.SubElement(states, "hmiState", id="4260", parentId=str(dashboard), text="Tire profile")
    children = ET.SubElement(profile, "components")
    ET.SubElement(actions, "hmiAction", id="4261", target=profile.get("id"))
    group = ET.Element("button", id="4262", action="4261", text="Tire profile")
    options.insert(0, group)
    add_help(app, group, 4300, ("Set tire temperature", "and pressure colors."))

    def page(index, parent, title, summary):
        state = ET.SubElement(states, "hmiState", id=str(base + index),
                              parentId=str(parent), text=title)
        components = ET.SubElement(state, "components")
        ET.SubElement(components, "label", id=str(base + 30 + index),
                      model=str(3150 + summary))
        return components

    def link(container, index, title):
        action = str(base + 10 + index)
        ET.SubElement(actions, "hmiAction", id=action, target=str(base + index))
        return ET.SubElement(container, "button", id=str(base + 20 + index), text=title, action=action)

    def gauge(container, slot, title):
        ET.SubElement(container, "gauge", id=str(base + 40 + slot), text=title,
                      model=str(4000 + slot), changeAction=str(4020 + slot),
                      action=str(4040 + slot))

    temp_button = link(children, 0, "Tire temperature")
    add_help(app, temp_button, 4310, ("Set when tire colors", "change from cold", "to warm and hot."))
    temperature = page(0, profile.get("id"), "Tire temperature", 0)
    gauge(temperature, 0, "Cold")
    link(temperature, 1, "Warm")
    gauge(temperature, 1, "Hot")
    warm = page(1, base, "Warm range", 0)
    gauge(warm, 2, "Warm starts")
    gauge(warm, 3, "Hot starts")

    pressure_button = link(children, 2, "Tire pressure")
    add_help(app, pressure_button, 4320, ("Set cold or warm", "pressure ranges for", "the front and rear."))
    pressure = page(2, profile.get("id"), "Tire pressure", 1)
    for mode, title in enumerate(("Off", "Cold", "Warmed up")):
        ET.SubElement(pressure, "radiobutton", id=str(base + 50 + mode),
                      model=str(3110 + mode), action=str(3140 + mode), text=title)
    for axle, title in enumerate(("Front axle", "Rear axle")):
        link(pressure, 3 + axle, title)
        limits = page(3 + axle, base + 2, title, 2 + axle)
        for edge, name in enumerate(("Low", "High")):
            gauge(limits, 4 + 2 * axle + edge, name)
        ET.SubElement(limits, "button", id=str(base + 55 + axle),
                      action=str(3143 + axle), text="Clear range")
