"""Generate the Options > Display > Trackday submenus (trackday_values.h).

ID range 6000..6399 is isolated from upstream #58 Tuning options (5300..5699)
and #100 Fonts menu (5800..5831).
"""
from pathlib import Path
import sys
from tempfile import NamedTemporaryFile
from xml.etree import ElementTree as ET
from zipfile import ZIP_DEFLATED, ZipFile

from footer_layout import (
    BUTTON_GAP,
    BUTTON_WIDTH,
    CONTENT_WIDTH,
    FOOTER_ACTIONS,
    MHD_ACTION,
    STATS_ACTION,
    TAB_ACTIONS,
    TRACKDAY_ACTION,
    button_left,
)
from menu_help import add_help
import stats_footer

STATE, BUTTON, OPEN = 6000, 6001, 6002
MODEL_BASE, ACTION_BASE, RADIO_BASE, HELP_BASE = 6060, 6080, 6100, 6130

GROUPS = (
    (6010, "Gauge style", (
        "Solid bar",
        "Segmented bar",
        "Arc fill",
        "Arc pointer",
        "Arc needle",
        "Whisker bar",
    )),
    (6020, "G layout", (
        "Clean rings",
        "Cardinal peaks",
        "Axis G-bars",
    )),
    (6030, "G tracer", (
        "Line tracer",
        "Fading dots",
        "Swept ribbon",
        "Area slice",
    )),
    (6040, "G persistence", (
        "Short (0.5 s)",
        "Medium (2 s)",
        "Long (5 s)",
        "Extended (10 s)",
        "Max (12 s)",
    )),
)

INTRO = ("Set Trackday gauge", "and G-meter views.")

GROUP_HELP = {
    "Gauge style": INTRO + ("Choose bar or arc", "vital gauge form."),
    "G layout": INTRO + ("Choose friction", "rings or G-bars."),
    "G tracer": INTRO + ("Choose how recent", "G history trails."),
    "G persistence": INTRO + ("Set time window of", "the G-meter trail."),
}

CHOICE_HELP = {
    "Solid bar": ("Fill a flat bar", "with limit ticks."),
    "Segmented bar": ("Light 40 flat steps", "at 5F or 2.5 PSI."),
    "Arc fill": ("Fill a wide 140 deg", "arc to the value."),
    "Arc pointer": ("Show zone arc with", "a chevron pointer."),
    "Arc needle": ("Sweep an outer", "orange pointer over", "the 140 deg arc."),
    "Whisker bar": ("Fixed zone spine", "with chevron mark."),
    "Clean rings": ("Neutral 0.5 to 1.5g", "rings and axes."),
    "Cardinal peaks": ("Show peak g values", "outside N/S/E/W."),
    "Axis G-bars": ("Four segmented arms", "with peak markers."),
    "Line tracer": ("Tapered line path", "behind the G ball."),
    "Fading dots": ("Discrete samples", "that shrink back."),
    "Swept ribbon": ("Tapered ribbon", "along recent G."),
    "Area slice": ("Origin-anchored", "decaying G wedges."),
    "Short (0.5 s)": ("Keep the last", "0.5 s of G trail."),
    "Medium (2 s)": ("Keep the last", "2 s of G trail."),
    "Long (5 s)": ("Default 5 s trail", "for one corner."),
    "Extended (10 s)": ("Keep 10 s across", "linked corners."),
    "Max (12 s)": ("Maximum 12 s trail", "for complex turns."),
}


def add_trackday_menu(app):
    actions, models, states = (app.find(name) for name in ("actions", "models", "hmiStates"))
    if actions.find(f"raAction[@id='{TRACKDAY_ACTION}']") is None:
        ET.SubElement(actions, "raAction", id=str(TRACKDAY_ACTION))
    ET.SubElement(actions, "hmiAction", id=str(OPEN), target=str(STATE))
    root_button = ET.Element("button", id=str(BUTTON), action=str(OPEN), text="Trackday")
    folder = ET.SubElement(states, "hmiState", id=str(STATE), parentId="100", text="Trackday")
    children = ET.SubElement(folder, "components")

    help_id = HELP_BASE
    add_help(app, root_button, help_id, INTRO)
    help_id += 10

    slot = 0
    for group_state, title, choices in GROUPS:
        open_id = group_state + 2
        btn_id = group_state + 1
        ET.SubElement(actions, "hmiAction", id=str(open_id), target=str(group_state))
        group_btn = ET.SubElement(children, "button", id=str(btn_id), action=str(open_id), text=title)
        add_help(app, group_btn, help_id, GROUP_HELP[title])
        help_id += 10

        sub = ET.SubElement(states, "hmiState", id=str(group_state), parentId=str(STATE), text=title)
        sub_comps = ET.SubElement(sub, "components")
        for choice in choices:
            model_id = MODEL_BASE + slot
            action_id = ACTION_BASE + slot
            radio_id = RADIO_BASE + slot
            ET.SubElement(models, "raBoolModel", id=str(model_id))
            ET.SubElement(actions, "raAction", id=str(action_id))
            radio = ET.SubElement(sub_comps, "radiobutton", id=str(radio_id),
                                  model=str(model_id), action=str(action_id), text=choice)
            add_help(app, radio, help_id, CHOICE_HELP[choice])
            help_id += 10
            slot += 1

    return root_button


def sync_payload(payload_dir):
    """Update SupraLink.xml and SupraLink_ALL_Images.zip in payload_dir for Trackday.

    Preserves all upstream #58 Tuning options (MHD+/bootmod3/MG Flasher),
    #100 Fonts menu, and optional 7/8-tab footer image sets.
    """
    xml_path = payload_dir / "SupraLink.xml"
    tree = ET.parse(xml_path)
    app = tree.find("pluginApp")
    actions = app.find("actions")
    events = app.find("events")
    states = app.find("hmiStates")
    root = states.find("hmiState[@id='100']")
    comps = root.find("components")

    # Replace footer buttons 350..359 and their focus/selection actions cleanly.
    first_btn_idx = None
    for idx, child in enumerate(list(comps)):
        cid = int(child.get("id", "0"))
        if child.tag == "button" and 350 <= cid <= 359:
            if first_btn_idx is None:
                first_btn_idx = idx
            comps.remove(child)
    if first_btn_idx is None:
        first_btn_idx = len(comps)

    for act in list(actions):
        aid = int(act.get("id", "0"))
        if act.tag == "raAction" and 2480 <= aid <= 2489:
            actions.remove(act)
    for ev in list(events):
        eid = int(ev.get("id", "0"))
        if ev.tag == "focusEvent" and 2500 <= eid <= 2509:
            events.remove(ev)

    def make_tab_button(tab_index, total_tabs, action_id, selection_id, hidden=False):
        left = button_left(tab_index, total_tabs, CONTENT_WIDTH) - BUTTON_GAP // 2
        btn = ET.Element("button", id=str(350 + tab_index), action=str(action_id),
                         selectAction=str(selection_id), text=" ")
        props = ET.SubElement(btn, "properties")
        for key, value in ((20, left + 24), (21, 413), (9, BUTTON_WIDTH + BUTTON_GAP), (10, 46), (25, 1)):
            ET.SubElement(props, "property", id=str(key), value=str(value))
        if hidden:
            ET.SubElement(props, "property", id="3", value="false")
        return btn

    new_buttons = []
    # Six always-visible dashboard tabs (0..5, including Trackday as tab 5 / action 59).
    for i, action_id in enumerate(TAB_ACTIONS):
        sel_id = 2480 + i
        new_buttons.append(make_tab_button(i, len(TAB_ACTIONS), action_id, sel_id, hidden=False))
        ET.SubElement(events, "focusEvent", id=str(2500 + i), target=str(350 + i))
        ET.SubElement(actions, "raAction", id=str(sel_id))

    # Optional tab 6: MHD+ / bootmod3 / MG Flasher (action 58), hidden by default.
    mhd_idx = len(TAB_ACTIONS)
    mhd_sel = 2480 + mhd_idx
    new_buttons.append(make_tab_button(mhd_idx, len(TAB_ACTIONS) + 1, MHD_ACTION, mhd_sel, hidden=True))
    ET.SubElement(events, "focusEvent", id=str(2500 + mhd_idx), target=str(350 + mhd_idx))
    ET.SubElement(actions, "raAction", id=str(mhd_sel))

    # Optional tab 7: Head unit stats (action 57), hidden by default.
    stats_idx = len(TAB_ACTIONS) + 1
    stats_sel = 2480 + stats_idx
    new_buttons.append(make_tab_button(stats_idx, len(FOOTER_ACTIONS), STATS_ACTION, stats_sel, hidden=True))
    ET.SubElement(events, "focusEvent", id=str(2500 + stats_idx), target=str(350 + stats_idx))
    ET.SubElement(actions, "raAction", id=str(stats_sel))
    comps[first_btn_idx:first_btn_idx] = new_buttons

    # Remove any prior Trackday Options entries (6000..6399) so sync_payload is idempotent.
    display = states.find("hmiState[@id='5200']/components")
    for child in list(display):
        if child.get("text") == "Trackday":
            display.remove(child)
    for group_name in ("actions", "models", "hmiStates"):
        grp = app.find(group_name)
        for item in list(grp):
            iid = int(item.get("id", "0"))
            if 6000 <= iid <= 6399:
                grp.remove(item)

    td_btn = add_trackday_menu(app)
    td_folder = states.find(f"hmiState[@id='{STATE}']")
    td_folder.set("parentId", "5200")
    display.append(td_btn)

    ET.indent(tree)
    xml_path.write_bytes(ET.tostring(tree.getroot(), encoding="utf-8", xml_declaration=True))

    # Update all footer sprites (52000..52005 and every optional 7/8-tab set) in SupraLink_ALL_Images.zip.
    art = Path(__file__).with_name("artwork")
    replacements = {f"{52000 + p}.png": (art / f"footer-{p}.png").read_bytes()
                    for p in range(len(TAB_ACTIONS))}
    for stem, first, extras in stats_footer.SETS:
        for slot in range(stats_footer.PAGES + len(extras)):
            replacements[f"{first + slot}.png"] = (art / f"{stem}-{slot}.png").read_bytes()
    for stem, image_id, _ in stats_footer.BM3_SETS + stats_footer.MG_SETS:
        replacements[f"{image_id}.png"] = (art / f"{stem}-{stats_footer.PAGES}.png").read_bytes()

    zip_path = payload_dir / "SupraLink_ALL_Images.zip"
    with NamedTemporaryFile(dir=payload_dir, delete=False) as tmp:
        staged = Path(tmp.name)
    try:
        with ZipFile(zip_path) as src, ZipFile(staged, "w", ZIP_DEFLATED) as dst:
            seen = set()
            for entry in src.infolist():
                data = replacements.get(entry.filename)
                dst.writestr(entry, src.read(entry) if data is None else data)
                seen.add(entry.filename)
            for name, data in sorted(replacements.items()):
                if name not in seen:
                    dst.writestr(name, data)
        staged.replace(zip_path)
    finally:
        staged.unlink(missing_ok=True)


if __name__ == "__main__":
    default_payload = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink"
    target = Path(sys.argv[1]) if len(sys.argv) > 1 else default_payload
    sync_payload(target)
