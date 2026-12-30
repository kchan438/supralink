"""Native platform picker and inline feature groups. IDs match plugin.cpp."""
from xml.etree import ElementTree as ET
from textwrap import wrap

import bm3_menu as bm
import mg_menu as mg
import mhd_menu as mhd
from menu_help import add_help

STATE = "5300"
PLATFORMS = (
    ("Stock", "Hide tuning and stop tuning requests. This does not restore a factory tune."),
    ("MHD+", "Requires MHD+. Experimental MOST fallback. Shows the last accepted map only."),
    ("bootmod3", "Requires supported CustomROM. Experimental MOST fallback except burbles. Reads the map back."),
    ("MG Flasher", "Requires Custom Code 7.3 to 7.3.4. Experimental MOST fallback. Set the DME profile first."),
)
FLAP = "Request open or closed. Choose automatic for normal DME control."
COOLING = "Request maximum cooling. MHD+ needs a running engine to switch it on."
MG_HELP = (
    "Match the DME to the A2L prefix. A wrong profile can target the wrong settings.",
    "Refresh to see the last map slot. Use MG Flasher to change maps.",
    "Refresh to see the burble setting. Use MG Flasher to change it.",
    "Request maximum cooling with a compatible cooling calibration.",
    "Set the RPM target for a map with antilag enabled.",
    FLAP,
    "Enable or disable the limit set by a valet-capable map.",
    "Use the configured ethanol value on a compatible flex fuel map.",
    "Set the ethanol percentage for override. Match the actual fuel.",
    "Request a radiator flap position on a Gen 2 DME only.",
)


def add_tuning(app):
    states, models, actions = (app.find(tag) for tag in ("hmiStates", "models", "actions"))
    options = states.find("hmiState[@id='100']/optionComponents")
    title = "Tuning options"
    root = ET.SubElement(options, "button", id="5301", action="5302", text=title)
    ET.SubElement(actions, "hmiAction", id="5302", target=STATE)
    state = ET.SubElement(states, "hmiState", id=STATE, parentId="100", text=title)
    rows = ET.SubElement(state, "components")
    previews = iter(range(5500, 6500, 10))

    def help_text(row, description):
        lines = wrap(description, 20)
        assert len(lines) <= 8
        add_help(app, row, next(previews), lines)

    def choice(parent, name, widget, model, action, tag="radiobutton"):
        ET.SubElement(models, "raBoolModel", id=str(model))
        ET.SubElement(actions, "raAction", id=str(action))
        return ET.SubElement(parent, tag, id=str(widget), model=str(model), action=str(action), text=name)

    def status(parent, widget, model):
        if models.find(f"raDataModel[@id='{model}']") is None:
            ET.SubElement(models, "raDataModel", id=str(model), modelType="Richtext")
        ET.SubElement(parent, "label", id=str(widget), model=str(model))

    def group(title, description, link, action, target, names, ids, label, model):
        ET.SubElement(actions, "hmiAction", id=str(action), target=str(target))
        button = ET.SubElement(rows, "button", id=str(link), action=str(action), text=title)
        help_text(button, description)
        child = ET.SubElement(states, "hmiState", id=str(target), parentId=STATE, text=title)
        items = ET.SubElement(child, "components")
        status(items, label, model)
        for i, name in enumerate(names):
            radio = choice(items, name, *(base + i for base in ids))
            radio.set("previewModel", button.get("previewModel"))

    help_text(root, "Choose controls for an existing tune. Selection alone sends no commands.")
    status(rows, 5303, 5304)
    ET.SubElement(actions, "raAction", id=str(mhd.MHD_ACTION))
    for suite, (name, description) in enumerate(PLATFORMS):
        help_text(choice(rows, name, 5310+suite, 5320+suite, 5330+suite), description)
        if not suite:
            continue
        if suite == 1:
            for j, (label, tip, start, end) in enumerate((
                ("Maps", "Request map 1 to 4. MHD+ reports acceptance only.", 0, 4),
                ("Max Cooling", COOLING, 4, 6), ("Exhaust flap", FLAP, 6, 9)
            )):
                group(label, tip, 3761+j*2, 3760+j*2, 3750+j, mhd.NAMES[start:end],
                      (3770+start, 3610+start, 3800+start), 3780+j, 3620)
        elif suite == 2:
            ET.SubElement(actions, "raAction", id="5370")
            refresh = ET.SubElement(rows, "button", id="5371", action="5370", text="Read current map")
            help_text(refresh, "Set up a temporary diagnostic ID and read the map on a supported CustomROM.")
            status(rows, 5372, 4512)
            start = 0
            tips = ("Switch maps and verify the result on a supported CustomROM.", FLAP,
                    "Turn cabin engine sound on or off with compatible Active Sound.",
                    "Set a burble preset on a compatible CustomROM over ENET.")
            for j, target in enumerate(bm.STATES):
                group(bm.GROUPS[j], tips[j], target+3 if j else 4501, target+4 if j else 4500,
                      target, bm.CHOICES[j], (4580+start, 4600+start, 4560+start), target+1, target+2)
                start += len(bm.CHOICES[j])
        else:
            ET.SubElement(actions, "raAction", id="4820")
            refresh = ET.SubElement(rows, "button", id="4715", action="4820", text=mg.REFRESH)
            help_text(refresh, "Read current DME settings with the selected profile.")
            status(rows, 4711, 4712)
            for j, (target, start, (_, label, names)) in enumerate(zip(mg.STATES, mg.request_numbers(), mg.SUBMENUS)):
                group(label, MG_HELP[j], target+3, target+4, target, names,
                      (4920+start, 5020+start, 4820+start), target+1, target+2)
        lock = choice(rows, "Lock dashboard tiles", 5340+suite, 5350+suite, 5360+suite, "checkbox")
        help_text(lock, "Ignore tile taps for this platform. Options controls remain available.")
