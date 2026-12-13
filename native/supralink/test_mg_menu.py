import re
import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

import mg_menu as menu
import mhd_menu

HERE = Path(__file__).resolve().parent
PAYLOAD = HERE.parents[1] / "installer/payload/SupraLink"
# The pieces describe() in mg_flasher_worker.c writes a setting with; test_mg_view.cpp
# covers whole messages.
DESCRIBE = {"%s: ", "%s: unavailable", "Verified: ", "%u RPM", "%.2f%%", "%u%%", "0x%02X", "%u"}


class MgMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")
        cls.root = cls.app.find("hmiStates/hmiState[@id='100']")
        cls.plugin = (HERE / "plugin.cpp").read_text(encoding="utf-8")
        cls.view = (HERE / "mg_view.h").read_text(encoding="utf-8")
        cls.worker = (HERE / "mg_flasher_worker.c").read_text(encoding="utf-8")

    def state(self, state_id):
        return self.app.find(f"hmiStates/hmiState[@id='{state_id}']")

    def test_options_row_opens_the_main_state(self):
        row = self.root.find(f"optionComponents/button[@id='{menu.ROW_BUTTON}']")
        self.assertEqual(row.get("text"), menu.ROW)
        action = self.app.find(f"actions/hmiAction[@id='{row.get('action')}']")
        self.assertEqual(action.get("target"), str(menu.MAIN))
        self.assertEqual(self.state(menu.MAIN).get("parentId"), "100")

    def test_main_state_follows_the_original(self):
        items = list(self.state(menu.MAIN).find("components"))
        self.assertEqual((items[0].tag, items[0].get("text"), items[0].get("action")),
                         ("button", menu.REFRESH, str(menu.REQUESTS)))
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{menu.REQUESTS}']"))
        self.assertEqual((items[1].tag, items[1].get("model")), ("label", str(menu.MAIN + 2)))
        self.assertEqual([b.get("text") for b in items[2:]], [button for button, _, _ in menu.SUBMENUS])
        for button, sub in zip(items[2:], menu.STATES):
            action = self.app.find(f"actions/hmiAction[@id='{button.get('action')}']")
            self.assertEqual(action.get("target"), str(sub))
            self.assertEqual(self.state(sub).get("parentId"), str(menu.MAIN))

    def test_each_submenu_has_its_status_line_and_the_original_choices(self):
        seen = set()
        for state_id, first, (_, title, choices) in zip(menu.STATES, menu.request_numbers(), menu.SUBMENUS):
            state = self.state(state_id)
            self.assertEqual(state.get("text"), title)
            items = list(state.find("components"))
            self.assertEqual((items[0].tag, items[0].get("id"), items[0].get("model")),
                             ("label", str(state_id + 1), str(state_id + 2)))
            self.assertEqual(self.app.find(f"models/raDataModel[@id='{state_id + 2}']").get("modelType"), "Richtext")
            radios = items[1:]
            self.assertEqual([r.get("text") for r in radios], list(choices))
            for request, radio in enumerate(radios, first):
                self.assertEqual(radio.tag, "radiobutton")
                self.assertEqual((radio.get("action"), radio.get("model")),
                                 (str(menu.REQUESTS + request), str(menu.INDICATORS + request)))
                self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{menu.INDICATORS + request}']"))
                seen.add(request)
            self.assertLessEqual(len(items), 60)
        self.assertEqual(seen, set(range(1, 94)))

    def test_choices_match_the_view_and_the_routes(self):
        table = re.search(r"choices\[GROUPS\]=\{(.*?)\};", self.view, re.S).group(1)
        rows = [tuple(map(int, row)) for row in re.findall(r"\{(\d+),(\d+),(\d+)\}", table)]
        self.assertEqual(rows[0], (0, 1, 1))
        # iDriveDeck's mg_menu_routes.inc: slots 0-4, burbles 0-5, cooling, antilag
        # 15-60, exhaust, valet, ethanol, ethanol value 0-100 by 5, radiator.
        self.assertEqual(rows[1:], [(0, 5, 1), (0, 6, 1), (0, 2, 1), (15, 46, 1), (0, 3, 1), (0, 2, 1), (0, 2, 1),
                                    (0, 21, 5), (0, 3, 1)])
        for (_, _, choices), (first, count, step) in zip(menu.SUBMENUS[1:], rows[1:]):
            self.assertEqual(len(choices), count)
        self.assertEqual(menu.SUBMENUS[4][2][0], "1,500 RPM")
        self.assertEqual(menu.SUBMENUS[4][2][-1], "6,000 RPM")
        self.assertEqual(menu.SUBMENUS[8][2][12], "60%")
        # The names the worker prints for burbles and flaps are the menu's choices.
        self.assertIn('{"OEM","App Slider","Level 1","Level 2","Level 3","Off"}', self.worker)
        self.assertIn('{"OEM","Closed","Open"}', self.worker)
        self.assertEqual(menu.SUBMENUS[2][2], ("OEM", "App Slider", "Level 1", "Level 2", "Level 3", "Off"))

    def test_modes_and_labels_match_the_worker(self):
        # The worker's feature table: option and the label describe() writes.
        labels = dict(re.findall(r'\{"(--[a-z-]+)", "([^"]+)"', self.worker))
        modes = re.findall(r'"(--[a-z-]+)"', re.search(r"modes\[GROUPS\]=\{(.*?)\};", self.view, re.S).group(1))
        names = re.findall(r'"([^"]*)"', re.search(r"labels\[GROUPS\]=\{(.*?)\};", self.view, re.S).group(1))
        self.assertEqual((modes[0], names[0]), ("--status", ""))
        self.assertEqual(len(modes), 10)
        for mode, name in zip(modes[1:], names[1:]):
            self.assertEqual(labels[mode], name)

    def test_view_knows_every_worker_message(self):
        printed = set(re.findall(r'(?:printf|puts)\("([^"]+?)(?:\\n)?"', self.worker))
        test = (HERE / "test_mg_view.cpp").read_text(encoding="utf-8")
        listed = set(re.findall(r'^\s*\{"([^"]+)",\d', test, re.M))
        self.assertEqual(printed, listed | DESCRIBE)

    def test_ids_stay_clear_of_other_menus(self):
        ids = [int(e.get("id")) for e in self.app.iter() if e.tag != "property" and (e.get("id") or "").isdigit()]
        near = [i for i in ids if 4620 <= i < 5200]
        self.assertEqual(len(near), len(set(near)))
        self.assertTrue(all(4700 <= i <= 5113 for i in near))

    def test_dashboard_stays_within_sixty_components(self):
        self.assertLessEqual(len(list(self.root.find("components"))), 60)

    def test_plugin_registers_the_generated_ids(self):
        for number in (menu.ROW_BUTTON, menu.REQUESTS, menu.INDICATORS, menu.MAIN + 2, menu.STATES[0] + 2):
            self.assertRegex(self.plugin, rf"\b{number}u?\b")
        self.assertIn("MG(93)", self.plugin)
        self.assertIn('"mg-flasher-profile"', self.plugin)
        # mgStatusModel: 4712 for Refresh, 4722+10*group, which is each submenu's model.
        for group, state_id in enumerate(menu.STATES[1:], 1):
            self.assertEqual(4722 + 10 * group, state_id + 2)
        # All suites share the MHD+ tiles.
        self.assertIn("mgui::press(mg,tile)", self.plugin)
        self.assertEqual(mhd_menu.BODY_TARGETS, 320)


if __name__ == "__main__":
    unittest.main()
