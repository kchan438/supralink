"""Generate the two native ID6 settings menus for each dashboard's Options key."""
from xml.etree import ElementTree as ET


def add_tire_menus(app):
    actions, models, states = (app.find(name) for name in ("actions", "models", "hmiStates"))
    # Identifiers shared with the plugin: six gauges, three modes, two clear actions.
    for field in range(6):
        temperature = field < 2
        high = field % 2
        ET.SubElement(models, "raGaugeModel", id=str(3100 + field), increment="1",
                      min=str(-76 + high if temperature else 1 + high),
                      max=str(391 + high if temperature else 999 + high),
                      value=str((95, 140)[field] if temperature else 300))
        for base in (3120, 3130):
            ET.SubElement(actions, "raAction", id=str(base + field))
    for index in range(5):
        ET.SubElement(actions, "raAction", id=str(3140 + index))
    for mode in range(3):
        ET.SubElement(models, "raBoolModel", id=str(3110 + mode))
    for summary in range(4):
        ET.SubElement(models, "raDataModel", id=str(3150 + summary), modelType="Richtext")

    # The hub's native Back target is a static parentId. Each dashboard needs its
    # own state tree; both trees use the same settings, models and RA callbacks.
    for dashboard, base in ((100, 3200), (102, 3400)):
        options = states.find(f"hmiState[@id='{dashboard}']/optionComponents")
        def page(index, parent, title, summary):
            state = ET.SubElement(states, "hmiState", id=str(base + index),
                                  parentId=str(parent), text=title)
            components = ET.SubElement(state, "components")
            ET.SubElement(components, "label", id=str(base + 30 + index),
                          model=str(3150 + summary))
            return components

        def link(container, index, title, insert=None):
            action = str(base + 10 + index)
            ET.SubElement(actions, "hmiAction", id=action, target=str(base + index))
            button = ET.Element("button", id=str(base + 20 + index), text=title, action=action)
            if insert is None:
                container.append(button)
            else:
                container.insert(insert, button)

        def gauge(container, slot, field, title):
            ET.SubElement(container, "gauge", id=str(base + 40 + slot), text=title,
                          model=str(3100 + field), changeAction=str(3120 + field),
                          action=str(3130 + field))

        link(options, 0, "Tire temperature", 0)
        temperature = page(0, dashboard, "Tire temperature", 0)
        gauge(temperature, 0, 0, "Cold")
        link(temperature, 1, "Warm")
        gauge(temperature, 1, 1, "Hot")
        warm = page(1, base, "Warm range", 0)
        gauge(warm, 2, 0, "Warm starts")
        gauge(warm, 3, 1, "Hot starts")

        link(options, 2, "Tire pressure", 1)
        pressure = page(2, dashboard, "Tire pressure", 1)
        for mode, title in enumerate(("Off", "Cold", "Warmed up")):
            ET.SubElement(pressure, "radiobutton", id=str(base + 50 + mode),
                          model=str(3110 + mode), action=str(3140 + mode), text=title)
        for axle, title in enumerate(("Front axle", "Rear axle")):
            link(pressure, 3 + axle, title)
            limits = page(3 + axle, base + 2, title, 2 + axle)
            for edge, name in enumerate(("Low", "High")):
                gauge(limits, 4 + 2 * axle + edge, 2 + 2 * axle + edge, name)
            ET.SubElement(limits, "button", id=str(base + 55 + axle),
                          action=str(3143 + axle), text="Clear range")
