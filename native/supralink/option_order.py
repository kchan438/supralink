"""The order of the dashboard Options rows, grouped by what they change.

iDrive puts its own rows (Split screen, Control Display off) above these.
First the view: where the dashboard appears and how readings look, with the
peak markers and the reset that clears their values. Then the limits that
decide when a reading turns amber or red, from all readings to the tires and
the engine speed. MHD+, Bootmod3 and MG Flasher controls, for cars with
that flash only (the installer shows one of them at most), sit before the
developer settings, which come last.
"""

OPTIONS = ("SupraLink on full screen", "Units", "Color coding", "Peak markers", "Reset peak values",
           "Warning limits", "Tire profile", "Shift lights",
           "MHD+ controls", "Bootmod3 controls", "MG Flasher controls", "Developers options")


def order_options(app):
    """Sort the rows of Options by OPTIONS. A row that is not listed fails the
    build, so a new option gets its place on purpose. A listed row that is
    missing is skipped, so reverting an optional feature keeps the build."""
    options = app.find("hmiStates/hmiState[@id='100']/optionComponents")
    rows = list(options)
    unknown = [row.get("text") for row in rows if row.get("text") not in OPTIONS]
    if unknown:
        raise ValueError(f"Give these Options rows a place in option_order.py: {unknown}")
    for row in rows:
        options.remove(row)
    options.extend(sorted(rows, key=lambda row: OPTIONS.index(row.get("text"))))
