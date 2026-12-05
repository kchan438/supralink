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
        self.assertIsNotNone(self.app.find("actions/raAction[@id='10']"))
        self.assertEqual(self.app.find(f"models/raPreviewModel[@id='{entry.get('previewModel')}']").get("previewState"), "100")
        for state, event in ((100, 64), (102, 65)):
            options = self.app.findall(f"hmiStates/hmiState[@id='{state}']/optionComponents/checkbox[@model='153']")
            self.assertEqual([opt.get("action") for opt in options], ["61", "62"])
            for option, callback, target in zip(options, ("63", "66"), ("102", "100")):
                action = self.app.find(f"actions/combinedAction[@id='{option.get('action')}']")
                self.assertEqual(action.get("sync"), "true")
                save, navigate = list(action.find("actions"))
                self.assertEqual((save.tag, save.get("id")), ("raAction", callback))
                self.assertEqual((navigate.tag, navigate.get("target")), ("hmiAction", target))
            self.assertEqual(self.app.find(f"events/focusEvent[@id='{event}']").get("target"), str(state))

    def test_only_dashboard_states_disable_the_cursor_link(self):
        states = self.app.findall("hmiStates/hmiState")
        self.assertEqual({state.get("id") for state in states
                          if state.get("disableCursorLink") == "true"}, {"100", "102"})

    def test_rotation_dispatches_selection_separately_from_a_press(self):
        actions = {a.get("id") for a in self.app.findall("actions/raAction")}
        for state, first_button, first_selection in ((100, 350, 2480), (102, 2350, 2490)):
            for page in range(6):
                with self.subTest(state=state, page=page):
                    button = self.app.find(
                        f"hmiStates/hmiState[@id='{state}']/components/button[@id='{first_button+page}']")
                    selection = button.get("selectAction")
                    self.assertEqual(selection, str(first_selection + page))
                    self.assertIn(selection, actions)
                    self.assertNotEqual(selection, button.get("action"))

    def test_footer_focus_and_touch_share_six_targets_with_theme_clearance(self):
        # y coordinates are in each native state's coordinate system. The J29
        # default cursor rectangle offsets the supplied vertical position by 7.
        for state_id, first_id, footer_top, bottom in [(100, 350, 413, 459), (102, 2350, 430, 480)]:
            with self.subTest(state=state_id):
                buttons = self.app.findall(f"hmiStates/hmiState[@id='{state_id}']/components/button")
                focusable = []
                previous_right = 0
                for button in buttons:
                    props = {int(p.get("id")): p.get("value") for p in button.findall("properties/property")}
                    if props.get(2) == "false":
                        continue
                    focusable.append(int(button.get("id")))
                    self.assertEqual(int(button.get("action")), (48,49,50,51,52,54)[len(focusable)-1])
                    self.assertEqual(props[25], "1")
                    x, y, width, height = (int(props[key]) for key in (20, 21, 9, 10))
                    self.assertGreater(x, previous_right)
                    self.assertGreaterEqual(width, 54)
                    self.assertGreaterEqual(height, 32)
                    self.assertGreater(y - 7, footer_top)
                    self.assertLessEqual(y + height, bottom)
                    previous_right = x + width
                self.assertEqual(focusable, list(range(first_id, first_id + 6)))

    def test_focus_events_target_each_page_button_in_both_views(self):
        for state, first_event in ((100, 2500), (102, 2400)):
            for page, action in enumerate((48,49,50,51,52,54)):
                with self.subTest(state=state, page=page):
                    event = self.app.find(f"events/focusEvent[@id='{first_event + page}']")
                    self.assertIsNotNone(event)
                    button = self.app.find(f"hmiStates/hmiState[@id='{state}']/components/button[@id='{event.get('target')}']")
                    self.assertIsNotNone(button)
                    self.assertEqual(int(button.get("action")), action)


if __name__ == "__main__":
    unittest.main()
