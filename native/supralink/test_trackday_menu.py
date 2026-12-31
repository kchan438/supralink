import re
import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

from option_order import folder_of
import trackday_menu as menu

HERE = Path(__file__).resolve().parent
PAYLOAD = HERE.parents[1] / "installer/payload/SupraLink"


class TrackdayMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")
        cls.plugin = (HERE / "plugin.cpp").read_text(encoding="utf-8")

    def test_trackday_folder_and_four_submenus_sit_under_display(self):
        display_id = folder_of("Trackday")
        display = self.app.find(f"hmiStates/hmiState[@id='{display_id}']")
        self.assertIsNotNone(display)
        btn = display.find("components/button[@text='Trackday']")
        self.assertIsNotNone(btn)
        opener = self.app.find(f"actions/hmiAction[@id='{btn.get('action')}']")
        folder = self.app.find(f"hmiStates/hmiState[@id='{opener.get('target')}']")
        self.assertEqual((folder.get("id"), folder.get("parentId"), folder.get("text")),
                         (str(menu.STATE), display_id, "Trackday"))

        buttons = folder.findall("components/button")
        self.assertEqual([b.get("text") for b in buttons], [title for _, title, _ in menu.GROUPS])
        self.assertNotIn("Scale labels", [b.get("text") for b in buttons])

        slot = 0
        for (group_state, title, choices), group_btn in zip(menu.GROUPS, buttons):
            group_open = self.app.find(f"actions/hmiAction[@id='{group_btn.get('action')}']")
            sub = self.app.find(f"hmiStates/hmiState[@id='{group_open.get('target')}']")
            self.assertEqual((sub.get("id"), sub.get("parentId"), sub.get("text")),
                             (str(group_state), str(menu.STATE), title))
            radios = sub.findall("components/radiobutton")
            self.assertEqual([r.get("text") for r in radios], list(choices))
            for radio in radios:
                self.assertEqual(radio.get("model"), str(menu.MODEL_BASE + slot))
                self.assertEqual(radio.get("action"), str(menu.ACTION_BASE + slot))
                self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{radio.get('model')}']"))
                self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{radio.get('action')}']"))
                slot += 1
        self.assertEqual(slot, 18)

    def test_all_trackday_controls_have_distinct_bounded_help_previews(self):
        names = ["Trackday"] + [title for _, title, _ in menu.GROUPS] + [
            choice for _, _, choices in menu.GROUPS for choice in choices
        ]
        explanations = set()
        for name in names:
            with self.subTest(row=name):
                row = next(n for n in self.app.iter()
                           if n.get("text") == name and n.tag in ("button", "radiobutton"))
                preview = self.app.find(f"models/raPreviewModel[@id='{row.get('previewModel')}']")
                self.assertIsNotNone(preview, name)
                state = self.app.find(f"hmiStates/hmiState[@id='{preview.get('previewState')}']")
                self.assertIsNotNone(state, name)
                lines = [n.get("text", "") for n in state.findall("components/label")]
                self.assertTrue(1 <= len(lines) <= 4, (name, lines))
                for line in lines:
                    self.assertTrue(0 < len(line) <= 20, (name, line))
                explanations.add(" ".join(lines))
        self.assertEqual(len(explanations), len(names))

    def test_plugin_binds_trackday_tab_and_menu_ids(self):
        self.assertIn("REGISTER(19)", self.plugin)
        self.assertRegex(self.plugin, r"\b6060u?\b")
        self.assertRegex(self.plugin, r"\b6080\b")
        self.assertRegex(self.plugin, r"\b6000\b")
        self.assertIn("TD_OPT(17,3,4)", self.plugin)


if __name__ == "__main__":
    unittest.main()
