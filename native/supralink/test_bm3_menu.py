import re
import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

import bm3_menu as menu
import mhd_menu

HERE = Path(__file__).resolve().parent
PAYLOAD = HERE.parents[1] / "installer/payload/SupraLink"


class Bm3MenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")
        cls.root = cls.app.find("hmiStates/hmiState[@id='100']")
        cls.plugin = (HERE / "plugin.cpp").read_text(encoding="utf-8")
        cls.view = (HERE / "bm3_view.h").read_text(encoding="utf-8")

    def state(self, state_id):
        return self.app.find(f"hmiStates/hmiState[@id='{state_id}']")

    def test_options_row_opens_the_maps(self):
        row = self.app.find(f"hmiStates/hmiState[@id='5300']/components/button[@id='{menu.ROW_BUTTON}']")
        self.assertEqual(row.get("text"), menu.ROW)
        action = self.app.find(f"actions/hmiAction[@id='{row.get('action')}']")
        self.assertEqual(action.get("target"), str(menu.STATES[0]))
        state = self.state(menu.STATES[0])
        self.assertEqual((state.get("parentId"), state.get("text")), ("5300", menu.ROW))

    def test_each_group_has_its_status_line_and_the_original_choices(self):
        request = 0
        for group, state_id in enumerate(menu.STATES):
            items = list(self.state(state_id).find("components"))
            self.assertEqual((items[0].tag, items[0].get("id"), items[0].get("model")),
                             ("label", str(state_id + 1), str(state_id + 2)))
            model = self.app.find(f"models/raDataModel[@id='{state_id + 2}']")
            self.assertEqual(model.get("modelType"), "Richtext")
            radios = [item for item in items if item.tag == "radiobutton"]
            self.assertEqual([r.get("text") for r in radios], list(menu.CHOICES[group]))
            for radio in radios:
                self.assertEqual(radio.get("action"), str(menu.REQUESTS + request))
                self.assertEqual(radio.get("model"), str(menu.INDICATORS + request))
                self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{menu.INDICATORS + request}']"))
                self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{menu.REQUESTS + request}']"))
                request += 1
        self.assertEqual(request, 13)

    def test_picker_opens_the_three_submenus(self):
        buttons = [item for item in self.state(5300).find("components") if item.get("id") in ("4523","4533","4543")]
        self.assertEqual([b.get("text") for b in buttons], list(menu.GROUPS[1:]))
        for button, sub in zip(buttons, menu.STATES[1:]):
            action = self.app.find(f"actions/hmiAction[@id='{button.get('action')}']")
            self.assertEqual(action.get("target"), str(sub))
            self.assertEqual(self.state(sub).get("parentId"), "5300")

    def test_ids_stay_clear_of_other_menus(self):
        ids = [int(e.get("id")) for e in self.app.iter() if e.tag != "property" and (e.get("id") or "").isdigit()]
        near = [i for i in ids if 4486 <= i < 4620]
        self.assertEqual(len(near), len(set(near)))
        # Below 4500 only the body swipe widget (resources.py) remains.
        self.assertTrue(all(4500 <= i < 4620 or 4490 <= i <= 4492 for i in near))

    def test_dashboard_stays_within_sixty_components(self):
        self.assertLessEqual(len(list(self.root.find("components"))), 60)

    def test_choices_match_the_view(self):
        table = re.search(r"names\[REQUESTS\]=\{(.*?)\};", self.view, re.S).group(1)
        self.assertEqual(tuple(re.findall(r'"([^"]+)"', table)), sum(menu.CHOICES, ()))

    def test_view_knows_every_worker_message(self):
        worker = (HERE / "bootmod3_suite_worker.c").read_text(encoding="utf-8")
        link = (HERE / "tuning_link.h").read_text(encoding="utf-8")
        printed = set(re.findall(r'(?:printf|puts)\("([^"]+?)(?:\\n)?"', worker + link))
        for expression in re.findall(r'puts\([^;]+\?([^;]+)\);', worker):
            printed.update(re.findall(r'"([^"]+)"', expression))
        test = (HERE / "test_bm3_view.cpp").read_text(encoding="utf-8")
        listed = set(re.findall(r'^\s*\{"([^"]+)",', test, re.M))
        self.assertEqual(printed, listed)

    def test_plugin_registers_the_generated_ids(self):
        for number in (menu.ROW_BUTTON, menu.REQUESTS, menu.INDICATORS, *menu.STATES):
            self.assertRegex(self.plugin, rf"\b{number}u?\b")
        self.assertIn("BM3(12)", self.plugin)
        self.assertIn('"tuning-suite"', self.plugin)
        # Both suites share the MHD+ tiles.
        self.assertIn("bm3ui::press(bm3,tile)", self.plugin)
        self.assertEqual(mhd_menu.BODY_TARGETS, 320)


if __name__ == "__main__":
    unittest.main()
