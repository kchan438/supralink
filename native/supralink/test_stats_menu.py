import re
import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

import stats_menu as menu
from footer_layout import FOOTER_ACTIONS, STATS_ACTION

HERE = Path(__file__).resolve().parent
PAYLOAD = HERE.parents[1] / "installer/payload/SupraLink"


class StatsMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")
        cls.plugin = (HERE / "plugin.cpp").read_text(encoding="utf-8")

    def test_checkbox_sits_in_developers_options_after_show_stale(self):
        options = self.app.find("hmiStates/hmiState[@id='100']/optionComponents")
        self.assertIsNone(options.find(f"checkbox[@text='{menu.NAME}']"))
        developers = self.app.find(f"hmiStates/hmiState[@id='{menu.DEVELOPERS}']")
        self.assertEqual((developers.get("text"), developers.get("parentId")), ("Developers options", "100"))
        texts = [item.get("text") for item in developers.find("components")]
        self.assertEqual(texts[texts.index("Show STALE") + 1], menu.NAME)
        box = developers.find(f"components/checkbox[@text='{menu.NAME}']")
        self.assertEqual((box.get("id"), box.get("action"), box.get("model")),
                         (str(menu.CHECKBOX), str(menu.ACTION), str(menu.MODEL)))
        self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{menu.MODEL}']"))
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{menu.ACTION}']"))

    def test_help_fits_the_preview(self):
        box = self.app.find(f".//checkbox[@text='{menu.NAME}']")
        model = self.app.find(f"models/raPreviewModel[@id='{box.get('previewModel')}']")
        state = self.app.find(f"hmiStates/hmiState[@id='{model.get('previewState')}']")
        lines = [label.get("text", "") for label in state.findall("components/label")]
        self.assertTrue(1 <= len(lines) <= 4)
        self.assertTrue(all(0 < len(line) <= 20 for line in lines), lines)

    def test_tab_is_the_last_footer_target(self):
        self.assertEqual(FOOTER_ACTIONS[-1], STATS_ACTION)
        button = self.app.find(f"hmiStates/hmiState[@id='100']/components/button[@id='{menu.BUTTON}']")
        self.assertEqual(button.get("action"), str(STATS_ACTION))
        self.assertEqual(button.get("selectAction"), str(2480 + menu.STATS_TAB))
        event = self.app.find(f"events/focusEvent[@id='{2500 + menu.STATS_TAB}']")
        self.assertEqual(event.get("target"), str(menu.BUTTON))
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{STATS_ACTION}']"))

    def test_plugin_registers_the_generated_ids(self):
        # action<17> handles raAction 40+17; the checkbox handler and model ids
        # are bound by number in plugin.cpp.
        self.assertEqual(STATS_ACTION, 40 + 17)
        self.assertIn("REGISTER(17)", self.plugin)
        for number in (menu.ACTION, menu.MODEL):
            self.assertRegex(self.plugin, rf"\b{number}u?\b")
        # Footer images 52000 + 10 * list + slot; the Head unit stats list is 1 (page_list.h).
        self.assertEqual(menu.FOOTER_IMAGES, 52000 + 10 * 1)
        self.assertIn("52000u+10u*list", (HERE / "topic_screen.h").read_text(encoding="utf-8"))
        self.assertRegex((HERE / "page_list.h").read_text(encoding="utf-8"), r"STATS=1\b")


if __name__ == "__main__":
    unittest.main()
