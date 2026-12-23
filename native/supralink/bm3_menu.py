"""bootmod3 controls from PR #58, in native request order (see tuning_menu.py)."""

ROW = "Maps"
# The groups and their choices in bm3_view.h request order: the original
# menu texts, with the map buttons as radiobuttons.
GROUPS = (ROW, "Exhaust flap", "Active Sound", "Burbles")
CHOICES = (("Map 1", "Map 2", "Map 3", "Map 4"),
           ("OEM control", "Request open", "Request closed"),
           ("Off", "On"),
           ("Off", "Aggression 4", "Aggression 8", "Aggression 12"))
ROW_ACTION, ROW_BUTTON = 4500, 4501
# One state per group: the maps (opened from Options), then the three submenus.
# A state S holds its label S+1 with the Richtext model S+2. The picker
# opens submenu S with button S+3 and its hmiAction S+4.
STATES = (4510, 4520, 4530, 4540)
REQUESTS, RADIOS, INDICATORS = 4560, 4580, 4600
