"""Generate the Options entries for the warning limits and the drive peaks."""
from xml.etree import ElementTree as ET

# Order matches warnings::Field in limit_settings.h.
LIMITS = ("Oil hot", "Coolant hot", "Gearbox hot", "Intake caution", "Intake critical",
          "Pressure margin", "Ignition caution", "Ignition critical")
# The summary label stays on screen only while a list fits the six visible
# rows, so the limits are split into two lists of at most five gauges.
GROUPS = ((3901, "Temperatures", range(0, 5)), (3902, "Oil pressure and ignition", range(5, 8)))
# Each list has its own summary label: the head unit reports a gauge list as
# shown as soon as Warning limits opens, so one shared line cannot follow it.
STATE, SUMMARY, LIST_SUMMARY = 3900, 3951, (3950, 3952)
GAUGE_MODEL, CHANGE, PRESS = 4100, 4120, 4140
RESTORE, RESET_PEAKS = 3961, 3913


def add_limit_menus(app):
    actions, models, states = (app.find(name) for name in ("actions", "models", "hmiStates"))
    options = states.find("hmiState[@id='100']/optionComponents")
    # As in the tire menus, each gauge reports relative turns from its own
    # midpoint; the summary line shows the limit itself.
    for slot in range(len(LIMITS)):
        ET.SubElement(models, "raGaugeModel", id=str(GAUGE_MODEL + slot), increment="1",
                      min="0", max="65534", value="32767")
        for base in (CHANGE, PRESS):
            ET.SubElement(actions, "raAction", id=str(base + slot))
    for model in (LIST_SUMMARY[0], SUMMARY, LIST_SUMMARY[1]):
        ET.SubElement(models, "raDataModel", id=str(model), modelType="Richtext")
    for action in (RESTORE, RESET_PEAKS):
        ET.SubElement(actions, "raAction", id=str(action))

    ET.SubElement(actions, "hmiAction", id="3910", target=str(STATE))
    ET.SubElement(options, "button", id="3911", action="3910", text="Warning limits")
    state = ET.SubElement(states, "hmiState", id=str(STATE), parentId="100", text="Warning limits")
    components = ET.SubElement(state, "components")
    ET.SubElement(components, "label", id="3930", model=str(SUMMARY))
    for index, (target, title, slots) in enumerate(GROUPS):
        ET.SubElement(actions, "hmiAction", id=str(3915 + 2 * index), target=str(target))
        ET.SubElement(components, "button", id=str(3914 + 2 * index), action=str(3915 + 2 * index), text=title)
    ET.SubElement(components, "button", id="3960", action=str(RESTORE), text="Restore defaults")
    for index, (target, title, slots) in enumerate(GROUPS):
        group = ET.SubElement(states, "hmiState", id=str(target), parentId=str(STATE), text=title)
        group_components = ET.SubElement(group, "components")
        ET.SubElement(group_components, "label", id=str(3931 + index), model=str(LIST_SUMMARY[index]))
        for slot in slots:
            ET.SubElement(group_components, "gauge", id=str(3940 + slot), text=LIMITS[slot],
                          model=str(GAUGE_MODEL + slot), changeAction=str(CHANGE + slot),
                          action=str(PRESS + slot))
    # Drive peaks last from the head unit start until this reset.
    ET.SubElement(options, "button", id="3912", action=str(RESET_PEAKS), text="Reset peak values")
