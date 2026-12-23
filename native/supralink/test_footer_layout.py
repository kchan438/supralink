import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

from option_order import folder_of


class FooterLayoutTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        payload = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink"
        cls.app = ET.parse(payload / "SupraLink.xml").getroot().find("pluginApp")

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
                         {"SupraLink on full screen", "Reset peak values", "Display", "Alerts and limits",
                          "Tuning options", "Developers options"})

    def test_back_can_reopen_the_factory_options_overlay(self):
        event = self.app.find("events/focusEvent[@id='4401']")
        self.assertIsNotNone(event, "Missing dashboard Options return event")
        target = self.app.find(f"models/raIntModel[@id='{event.get('targetModel')}']")
        self.assertIsNotNone(target)
        self.assertEqual((target.get("modelType"), target.get("value")), ("NativeStateID", "2"))

    def test_tuning_back_restores_options_like_developers(self):
        plugin = Path(__file__).with_name("plugin.cpp").read_text(encoding="utf-8")
        handlers = plugin.split("::optionsGroupFocus<false>", 1)[1].split("h.m_exec=", 1)[0]
        for state in (4270, 5300):
            self.assertIn(f"addHandler({state},1,h)", handlers)

    def test_units_menu_uses_the_shared_dashboard_parent(self):
        home = self.app.find(f"hmiStates/hmiState[@id='{folder_of('Units')}']")
        buttons = home.findall("components/button[@text='Units']")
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

    def test_diagnostic_connection_choices(self):
        group = self.app.find(".//optionComponents/button[@text='Developers options']")
        self.assertIsNotNone(group)
        opener = self.app.find(f"actions/hmiAction[@id='{group.get('action')}']")
        developers = self.app.find(f"hmiStates/hmiState[@id='{opener.get('target')}']")
        self.assertEqual(developers.get("parentId"), "100")
        self.assertEqual([item.get("text") for item in developers.find("components")][:3],
                         ["Diagnostic connection", "Search for gateway", "Show STALE"])
        search = developers.find("components/button[@text='Search for gateway']")
        self.assertEqual(search.get("action"), "4163")
        self.assertIsNotNone(self.app.find("actions/raAction[@id='4163']"))
        preview = self.app.find("hmiStates/hmiState[@id='5401']/components")
        for model in ("5406", "5407"):  # search result and independent connection hint
            self.assertIsNotNone(self.app.find(f"models/raDataModel[@id='{model}']"))
            self.assertIsNotNone(preview.find(f"label[@model='{model}']"))
        button = developers.find("components/button[@text='Diagnostic connection']")
        action = self.app.find(f"actions/hmiAction[@id='{button.get('action')}']")
        menu = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
        self.assertEqual(menu.get("parentId"), developers.get("id"))
        radios = menu.findall("components/radiobutton")
        self.assertEqual([r.get("text") for r in radios], ["Auto", "MOST only", "ENET only"])
        for i, radio in enumerate(radios):
            self.assertEqual(radio.get("action"), str(4160+i))
            self.assertEqual(radio.get("model"), str(4153+i))
            self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{radio.get('action')}']"))
            self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{radio.get('model')}']"))

    def test_shift_checkbox_drives_existing_action_and_persisted_state_model(self):
        group = self.app.find(".//components/button[@text='Shift lights']")
        action = self.app.find(f"actions/hmiAction[@id='{group.get('action')}']")
        menu = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
        self.assertEqual(menu.get("parentId"), folder_of("Shift lights"))
        row, alert = menu.findall("components/checkbox")
        self.assertEqual(row.get("text"), "RPM shift lights")
        self.assertEqual(alert.get("text"), "Flash for red alerts")
        self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{alert.get('model')}']"))
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{alert.get('action')}']"))
        self.assertIsNotNone(row)
        self.assertEqual((row.get("id"), row.get("model"), row.get("action")), ("300", "3636", "40"))
        self.assertIsNotNone(self.app.find("models/raBoolModel[@id='3636']"))
        self.assertIsNotNone(self.app.find("actions/raAction[@id='40']"))

    def test_tire_developer_and_shift_options_have_focused_help(self):
        controls = ("Tire profile", "Tire temperature", "Tire pressure", "Developers options",
                    "Show STALE", "Show head unit stats", "Diagnostic connection", "Auto", "MOST only", "ENET only", "Shift lights",
                    "RPM shift lights", "Shift points", "Flash for red alerts")
        previews = set()
        for name in controls:
            with self.subTest(name=name):
                row = next((n for n in self.app.iter() if n.get("text") == name and
                            n.tag in ("button", "checkbox", "radiobutton")), None)
                self.assertIsNotNone(row)
                model = self.app.find(f"models/raPreviewModel[@id='{row.get('previewModel')}']")
                self.assertIsNotNone(model)
                previews.add(model.get("id"))
                state = self.app.find(f"hmiStates/hmiState[@id='{model.get('previewState')}']")
                lines = [label.get("text", "") for label in state.findall("components/label")]
                self.assertTrue(1 <= len(lines) <= 4)
                self.assertTrue(all(0 < len(line) <= 20 for line in lines), lines)
        self.assertEqual(len(previews), len(controls))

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
        for page in range(6):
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
                self.assertEqual(int(button.get("action")), (48, 49, 51, 52, 54, 58, 57)[i])
                self.assertEqual(props[25], "1")
                rect = tuple(int(props[key]) for key in (20, 21, 9, 10))
                # MHD+ and Head unit stats start hidden in the sixth slot of a
                # six-tab list; plugin.cpp shows them and moves every tab to
                # the list it shows (page_list.h).
                if i < 5:
                    self.assertEqual(rect, (370 + 96*i, 413, 96, 46))
                    self.assertNotIn(3, props)
                else:
                    self.assertEqual(rect, (322 + 96*5, 413, 96, 46))
                    self.assertEqual(props[3], "false")

    def test_focus_events_target_each_page_button(self):
        for page, action in enumerate((48,49,51,52,54,58,57)):
            with self.subTest(page=page):
                event = self.app.find(f"events/focusEvent[@id='{2500 + page}']")
                self.assertIsNotNone(event)
                button = self.app.find(f"hmiStates/hmiState[@id='100']/components/button[@id='{event.get('target')}']")
                self.assertIsNotNone(button)
                self.assertEqual(int(button.get("action")), action)


if __name__ == "__main__":
    unittest.main()
