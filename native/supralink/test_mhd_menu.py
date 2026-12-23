import re
import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

import mhd_menu as menu
from footer_layout import FOOTER_ACTIONS, MHD_ACTION, STATS_ACTION, TAB_ACTIONS
from mhd_art import TILES
from swipe_widget import WIDGET_NAME

HERE = Path(__file__).resolve().parent
PAYLOAD = HERE.parents[1] / "installer/payload/SupraLink"


class MhdMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")
        cls.root = cls.app.find("hmiStates/hmiState[@id='100']")
        cls.plugin = (HERE / "plugin.cpp").read_text(encoding="utf-8")

    def test_tab_follows_the_dashboard_tabs_and_starts_hidden(self):
        self.assertEqual(FOOTER_ACTIONS, TAB_ACTIONS + (MHD_ACTION, STATS_ACTION))
        self.assertEqual((menu.MHD_PAGE, menu.BUTTON, MHD_ACTION), (5, 355, 40 + 18))
        button = self.root.find(f"components/button[@id='{menu.BUTTON}']")
        self.assertEqual(button.get("action"), str(MHD_ACTION))
        self.assertEqual(button.get("selectAction"), str(2480 + menu.MHD_PAGE))
        self.assertEqual(button.find("properties/property[@id='3']").get("value"), "false")
        event = self.app.find(f"events/focusEvent[@id='{2500 + menu.MHD_PAGE}']")
        self.assertEqual(event.get("target"), str(menu.BUTTON))
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{MHD_ACTION}']"))

    def test_tiles_reuse_the_overview_body_targets(self):
        # No component of its own: one swipe target per tile, in tile order.
        self.assertEqual(len(TILES), 7)
        self.assertIsNone(self.root.find("components/button[@id='370']"))
        for j in range(len(TILES)):
            target = self.root.find(f"components/gauge[@id='{menu.BODY_TARGETS + j}']")
            self.assertEqual(target.get("widgetName"), WIDGET_NAME)
            self.assertEqual(target.get("action"), str((47, 41, 42, 43, 44, 45, 46)[j]))

    def test_dashboard_stays_within_sixty_components(self):
        self.assertLessEqual(len(list(self.root.find("components"))), 60)

    def test_options_row_opens_the_controls(self):
        row = self.app.find(f"hmiStates/hmiState[@id='5300']/components/button[@id='{menu.ROW_BUTTON}']")
        self.assertEqual(row.get("text"), menu.ROW)
        action = self.app.find(f"actions/hmiAction[@id='{row.get('action')}']")
        state = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
        self.assertEqual((state.get("id"), state.get("parentId"), state.get("text")), (str(menu.STATE), "5300", menu.ROW))
        items = list(state.find("components"))
        self.assertEqual((items[0].tag, items[0].get("model")), ("label", str(menu.STATUS_MODEL)))
        self.assertEqual([(r.get("text"), r.get("action")) for state in (3750,3751,3752) for r in self.app.findall(f"hmiStates/hmiState[@id='{state}']/components/radiobutton")],
                         [(name, str(menu.REQUESTS + i)) for i, name in enumerate(menu.NAMES)])
        for radio in items[1:]:
            self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{radio.get('model')}']"))
            self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{radio.get('action')}']"))

    def test_names_match_the_view(self):
        view = (HERE / "mhd_view.h").read_text(encoding="utf-8")
        table = re.search(r"names\[REQUESTS\]=\{(.*?)\};", view, re.S).group(1)
        self.assertEqual(tuple(re.findall(r'"([^"]+)"', table)), menu.NAMES)

    def test_view_knows_every_worker_message(self):
        printed = set()
        for worker in ("mhd_maps_worker.c", "exhaust_flap_worker.c", "tuning_link.h"):
            source = (HERE / worker).read_text(encoding="utf-8")
            printed |= set(re.findall(r'(?:printf|puts)\(\s*"([^"]+?)(?:\\n)?"', source))
        test = (HERE / "test_mhd_view.cpp").read_text(encoding="utf-8")
        listed = set(re.findall(r'^\s*\{"([^"]+)",', test, re.M))
        self.assertEqual(printed, listed)

    def test_plugin_registers_the_generated_ids(self):
        self.assertIn("REGISTER(18)", self.plugin)
        for number in (menu.REQUESTS, menu.STATE, menu.ROW_BUTTON, menu.STATUS_MODEL, menu.INDICATORS,
                       menu.BODY_TARGETS):
            self.assertRegex(self.plugin, rf"\b{number}u?\b")
        self.assertIn('"tuning-suite"', self.plugin)
        # A tap on a tile target reaches the tile on the tuning page.
        self.assertIn("tuningTile(TapAction==7?0u:TapAction)", self.plugin)


if __name__ == "__main__":
    unittest.main()
