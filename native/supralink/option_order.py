"""The dashboard Options menu: the order of its rows and the folders they sit in.

iDrive puts its own rows (Split screen, Control Display off) above these.
Keep fullscreen and peak reset at the top. Group the display and warning
settings by purpose, then list developer settings last.
"""

from xml.etree import ElementTree as ET

# A folder row in Options: its title, its state (the button is state + 1, the
# action that opens it state + 2) and the rows it holds, in OPTIONS order.
FOLDERS = (("Display", 5200, ("Units", "Color coding", "Peak markers", "Fonts", "Trackday")),
           ("Alerts and limits", 5210, ("Warning limits", "Tire profile", "Shift lights")))
OPTIONS = ("SupraLink on full screen", "Reset peak values",
           *(name for _, _, rows in FOLDERS for name in rows), "Tuning options", "Developers options")
ROOT = "100"


def folder_of(row):
    """The id of the state that shows a row: its folder or Options itself."""
    for _, state, rows in FOLDERS:
        if row in rows:
            return str(state)
    return ROOT


def order_options(app):
    """Sort the rows of Options by OPTIONS and move them into FOLDERS. A row
    that is not listed fails the build, so a new option gets its place on
    purpose. A listed row that is missing is skipped, so reverting an optional
    feature keeps the build; a folder without rows is left out."""
    states = app.find("hmiStates")
    options = states.find(f"hmiState[@id='{ROOT}']/optionComponents")
    rows = list(options)
    unknown = [row.get("text") for row in rows if row.get("text") not in OPTIONS]
    if unknown:
        raise ValueError(f"Give these Options rows a place in option_order.py: {unknown}")
    for row in rows:
        options.remove(row)
    rows.sort(key=lambda row: OPTIONS.index(row.get("text")))
    actions = app.find("actions")
    opens = {action.get("id"): action.get("target") for action in actions.iter("hmiAction")}
    for title, state, members in FOLDERS:
        inside = [row for row in rows if row.get("text") in members]
        if not inside:
            continue
        ET.SubElement(actions, "hmiAction", id=str(state + 2), target=str(state))
        folder = ET.SubElement(states, "hmiState", id=str(state), parentId=ROOT, text=title)
        folder.append(ET.Element("components"))
        folder[0].extend(inside)
        # A submenu a row opens now steps back to the folder, not to Options.
        for row in inside:
            child = states.find(f"hmiState[@id='{opens.get(row.get('action'))}']")
            if child is not None and child.get("parentId") == ROOT:
                child.set("parentId", str(state))
        place = rows.index(inside[0])
        rows = [row for row in rows if row not in inside]
        rows.insert(place, ET.Element("button", id=str(state + 1), action=str(state + 2), text=title))
    options.extend(rows)
