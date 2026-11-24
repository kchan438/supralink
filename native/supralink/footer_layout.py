"""Horizontal footer geometry in pixels relative to the dashboard content."""
BUTTON_WIDTH = 64
BUTTON_GAP = 32
ICON_SIZE = 28


def button_left(index, count, content_width):
    group_width = count * BUTTON_WIDTH + (count - 1) * BUTTON_GAP
    return (content_width - group_width) // 2 + index * (BUTTON_WIDTH + BUTTON_GAP)
