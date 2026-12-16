import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

from option_order import FOLDERS, OPTIONS, folder_of, order_options

PAYLOAD = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink"


def app_with(*names):
    app = ET.fromstring("<pluginApp><actions/><hmiStates><hmiState id='100'><optionComponents/></hmiState></hmiStates></pluginApp>")
    options = app.find("hmiStates/hmiState/optionComponents")
    for name in names:
        ET.SubElement(options, "button", text=name)
    return app, options


class OptionOrderTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")

    def contents(self, state):
        return [row.get("text") for row in self.app.find(f"hmiStates/hmiState[@id='{state}']/components")]

    def test_options_keep_quick_rows_and_open_folders_for_the_settings(self):
        options = self.app.find("hmiStates/hmiState[@id='100']/optionComponents")
        self.assertEqual([row.get("text") for row in options], [
            "SupraLink on full screen", "Reset peak values", "Display", "Alerts and limits",
            "MHD+ controls", "Bootmod3 controls", "MG Flasher controls", "Developers options"])
        self.assertEqual(self.contents(5200), ["Units", "Color coding", "Peak markers"])
        self.assertEqual(self.contents(5210), ["Warning limits", "Tire profile", "Shift lights"])

    def test_folders_open_from_options_and_their_menus_step_back_to_them(self):
        options = self.app.find("hmiStates/hmiState[@id='100']/optionComponents")
        for title, state, members in FOLDERS:
            button = options.find(f"button[@text='{title}']")
            action = self.app.find(f"actions/hmiAction[@id='{button.get('action')}']")
            folder = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
            self.assertEqual((folder.get("id"), folder.get("parentId"), folder.get("text")), (str(state), "100", title))
            for row in folder.find("components"):
                self.assertEqual(folder_of(row.get("text")), str(state))
                opener = self.app.find(f"actions/hmiAction[@id='{row.get('action')}']")
                if opener is not None:
                    menu = self.app.find(f"hmiStates/hmiState[@id='{opener.get('target')}']")
                    self.assertEqual(menu.get("parentId"), str(state), row.get("text"))

    def test_developers_options_start_with_the_data_source(self):
        developers = self.app.find("hmiStates/hmiState[@id='4270']/components")
        self.assertEqual([row.get("text") for row in developers][:2], ["Diagnostic connection", "Show STALE"])

    def test_unlisted_row_fails_and_missing_row_is_skipped(self):
        app, options = app_with("Developers options", "Units", "SupraLink on full screen")
        order_options(app)
        self.assertEqual([row.get("text") for row in options],
                         ["SupraLink on full screen", "Display", "Developers options"])
        self.assertEqual([row.get("text") for row in app.find("hmiStates/hmiState[@id='5200']/components")], ["Units"])
        # A folder without its rows is left out.
        self.assertIsNone(app.find("hmiStates/hmiState[@id='5210']"))
        app, _ = app_with("Units", "Something new")
        with self.assertRaisesRegex(ValueError, "Something new"):
            order_options(app)
        self.assertEqual(len(set(OPTIONS)), len(OPTIONS))


if __name__ == "__main__":
    unittest.main()
