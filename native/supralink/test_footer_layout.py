import unittest
from pathlib import Path
from xml.etree import ElementTree as ET


class FooterLayoutTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        payload = Path(__file__).resolve().parents[2] / "installer/payload/BoostDeck"
        cls.app = ET.parse(payload / "BoostDeck.xml").getroot().find("pluginApp")

    def test_entry_and_fullscreen_option_route_through_app_actions(self):
        entry = self.app.find("entryButton")
        self.assertEqual(entry.get("action"), "10")
        root = self.app.find("hmiStates/hmiState[@id='100']")
        navigate = self.app.find("actions/hmiAction[@id='10']")
        self.assertIsNotNone(navigate, "entry should open the same dashboard root in either mode")
        self.assertEqual(navigate.get("target"), root.get("id"))
        self.assertIsNone(root.get("parentId"))
        self.assertIsNone(self.app.find("hmiStates/hmiState[@id='102']"))
        self.assertEqual(self.app.find(f"models/raPreviewModel[@id='{entry.get('previewModel')}']").get("previewState"), "100")
        options = root.findall("optionComponents/checkbox[@model='153']")
        self.assertEqual(len(options), 1)
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{options[0].get('action')}']"))
        self.assertEqual({item.get("text") for item in root.findall("optionComponents/*")},
                         {"Tire temperature", "Tire pressure", "Toggle shift lights", "SupraLink on full screen", "Units",
                          "Bar colors", "Show STALE", "Colored values", "Peak markers",
                          "MHD+ controls", "Warning limits", "Reset peak values"})

    def test_units_menu_returns_to_the_shared_dashboard(self):
        home = self.app.find("hmiStates/hmiState[@id='100']")
        buttons = home.findall("optionComponents/button[@text='Units']")
        self.assertEqual(len(buttons), 1)
        action = self.app.find(f"actions/hmiAction[@id='{buttons[0].get('action')}']")
        menu = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
        self.assertEqual(menu.get("parentId"), home.get("id"))
        radios = menu.findall("components/radiobutton")
        self.assertEqual([(r.get("text"), r.get("action")) for r in radios],
                         [("Imperial", "56"), ("Metric", "55")])
        for radio in radios:
            self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{radio.get('action')}']"))
            self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{radio.get('model')}']"))

    def test_mhd_tiles_and_menu_share_one_action_per_request(self):
        home = self.app.find("hmiStates/hmiState[@id='100']")
        actions = {a.get("id") for a in self.app.findall("actions/raAction")}
        names = ("Map 1", "Map 2", "Map 3", "Map 4", "Max Cooling off", "Max Cooling on",
                 "Exhaust flap auto", "Exhaust flap open", "Exhaust flap closed")
        buttons = home.findall("optionComponents/button[@text='MHD+ controls']")
        self.assertEqual(len(buttons), 1)
        target = self.app.find(f"actions/hmiAction[@id='{buttons[0].get('action')}']").get("target")
        menu = self.app.find(f"hmiStates/hmiState[@id='{target}']")
        self.assertEqual(menu.get("parentId"), home.get("id"))
        status = menu.find("components/label")
        self.assertEqual(self.app.find(f"models/raDataModel[@id='{status.get('model')}']").get("modelType"), "Richtext")
        radios = menu.findall("components/radiobutton")
        self.assertEqual([(r.get("text"), r.get("action"), r.get("model")) for r in radios],
                         [(name, str(3800 + i), str(3610 + i)) for i, name in enumerate(names)])
        for i, radio in enumerate(radios):
            with self.subTest(control=i):
                self.assertIn(radio.get("action"), actions)
                self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{radio.get('model')}']"))
        # Seven page tiles with their own actions; hidden until the MHD+ page shows.
        for i in range(7):
            with self.subTest(tile=i):
                tile = home.find(f"components/button[@id='{370 + i}']")
                self.assertEqual(tile.get("action"), str(3810 + i))
                self.assertIn(tile.get("action"), actions)
                props = {prop.get("id"): prop.get("value") for prop in tile.findall("properties/property")}
                self.assertEqual((props["2"], props["3"]), ("false", "false"))
        self.assertIsNone(home.find("components/button[@id='377']"))

    def test_dashboard_fits_the_id6_component_limit(self):
        # ID6 ignores every component after the 60th in a state: touches there do nothing.
        home = self.app.find("hmiStates/hmiState[@id='100']")
        self.assertLessEqual(len(home.find("components")), 60)

    def test_only_dashboard_states_disable_the_cursor_link(self):
        states = self.app.findall("hmiStates/hmiState")
        self.assertEqual({state.get("id") for state in states
                          if state.get("disableCursorLink") == "true"}, {"100"})

    def test_rotation_dispatches_selection_separately_from_a_press(self):
        actions = {a.get("id") for a in self.app.findall("actions/raAction")}
        for page in range(7):
            with self.subTest(page=page):
                button = self.app.find(f"hmiStates/hmiState[@id='100']/components/button[@id='{350 + page}']")
                selection = button.get("selectAction")
                self.assertEqual(selection, str(2480 + page))
                self.assertIn(selection, actions)
                self.assertNotEqual(selection, button.get("action"))

    def test_footer_targets_cover_whole_icon_slots_without_gaps(self):
        buttons = self.app.findall("hmiStates/hmiState[@id='100']/components/button")
        targets = [button for button in buttons if button.find(
            "properties/property[@id='2'][@value='false']") is None]
        self.assertEqual([int(button.get("id")) for button in targets], list(range(350, 357)))
        for i, button in enumerate(targets):
            with self.subTest(page=i):
                props = {int(prop.get("id")): prop.get("value")
                         for prop in button.findall("properties/property")}
                self.assertEqual(int(button.get("action")), (48, 49, 50, 51, 52, 54, 57)[i])
                self.assertEqual(props[25], "1")
                rect = tuple(int(props[key]) for key in (20, 21, 9, 10))
                self.assertEqual(rect, (274 + 96*i, 413, 96, 46))

    def test_focus_events_target_each_page_button(self):
        for page, action in enumerate((48,49,50,51,52,54,57)):
            with self.subTest(page=page):
                event = self.app.find(f"events/focusEvent[@id='{2500 + page}']")
                self.assertIsNotNone(event)
                button = self.app.find(f"hmiStates/hmiState[@id='100']/components/button[@id='{event.get('target')}']")
                self.assertIsNotNone(button)
                self.assertEqual(int(button.get("action")), action)


if __name__ == "__main__":
    unittest.main()
