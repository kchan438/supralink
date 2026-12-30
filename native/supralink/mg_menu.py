"""MG Flasher controls from PR #58, in native request order (see tuning_menu.py)."""

REFRESH = "Refresh current settings"
# The submenus in the original order: the button in the main state, the
# state's title and its choices (mgui::choices and the profiles of mg_view.h).
SUBMENUS = (
    ("DME profile for Custom Code 7.3–7.3.4", "DME profile",
     ("Gen 1 (A2L starts with R0 or R1)", "Gen 2 (A2L starts with R4 or F4)", "Disable live controls")),
    ("Maps (read only)", "Maps (read only)", tuple(f"Slot {n}" for n in range(5))),
    ("Burbles (read only)", "Burbles (read only)", ("OEM", "App Slider", "Level 1", "Level 2", "Level 3", "Off")),
    ("Max Cooling", "Max Cooling", ("Off", "On")),
    ("Antilag RPM", "Antilag RPM", tuple(f"{n * 100:,} RPM" for n in range(15, 61))),
    ("Exhaust flap", "Exhaust flap", ("OEM", "Closed", "Open")),
    ("Valet mode", "Valet mode", ("Off", "On")),
    ("Ethanol override", "Ethanol override", ("Off", "On")),
    ("Ethanol override value", "Ethanol override value", tuple(f"{n}%" for n in range(0, 101, 5))),
    ("Radiator flap (Gen 2)", "Radiator flap (Gen 2)", ("OEM", "Closed", "Open")),
)
# One state per submenu. A state S holds its label S+1
# with the Richtext model S+2. The picker opens submenu S with button S+3
# and its hmiAction S+4, and starts with the Refresh button.
MAIN, REFRESH_BUTTON = 4710, 4715
STATES = (4720, 4730, 4740, 4750, 4760, 4770, 4780, 4790, 4800, 4810)
# Request r (mgui order: 0 Refresh, 1-90 the settings, 91-93 the profiles) is
# raAction REQUESTS+r; from 1 on it has radiobutton RADIOS+r and model INDICATORS+r.
REQUESTS, RADIOS, INDICATORS = 4820, 4920, 5020
COMMANDS = 91


def request_numbers():
    """Each submenu's first request: the profiles come last, the settings from 1."""
    first, numbers = 1, []
    for _, _, choices in SUBMENUS[1:]:
        numbers.append(first)
        first += len(choices)
    assert first == COMMANDS
    return [COMMANDS] + numbers
