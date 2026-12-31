"""Horizontal footer geometry in pixels relative to the dashboard content."""
CONTENT_WIDTH = 1172   # topics::WIDTH, the dashboard page
BUTTON_WIDTH = 64
BUTTON_GAP = 32
ICON_SIZE = 28
# Action 53 is the existing detail-temperature tap, 55/56 the Units radios.
# Action 50 opened the former Coolant page,
# which is now the right half of Oil & Cooling.
# Action 59 opens the sandboxed Trackday all-in-one page (always-visible 6th tab).
TRACKDAY_ACTION = 59
TAB_ACTIONS = (48, 49, 51, 52, 54, TRACKDAY_ACTION)
# Optional tabs follow in page order (page_list.h): a selected tuning platform
# (tuning_menu.py), then Head unit stats when Options > Developers
# options > Show head unit stats shows it (stats_menu.py).
STATS_ACTION = 57
MHD_ACTION = 58
FOOTER_ACTIONS = TAB_ACTIONS + (MHD_ACTION, STATS_ACTION)


def button_left(index, count, content_width):
    group_width = count * BUTTON_WIDTH + (count - 1) * BUTTON_GAP
    return (content_width - group_width) // 2 + index * (BUTTON_WIDTH + BUTTON_GAP)
