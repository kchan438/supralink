"""Horizontal footer geometry in pixels relative to the dashboard content."""
BUTTON_WIDTH = 64
BUTTON_GAP = 32
ICON_SIZE = 28
# Action 53 is the existing detail-temperature tap, 55/56 the Units radios.
# Action 57 opens the MHD+ page. Action 50 opened the former Coolant page,
# which is now the right half of Oil & Cooling.
TAB_ACTIONS = (48, 49, 51, 52, 54, 57)


def button_left(index, count, content_width):
    group_width = count * BUTTON_WIDTH + (count - 1) * BUTTON_GAP
    return (content_width - group_width) // 2 + index * (BUTTON_WIDTH + BUTTON_GAP)
