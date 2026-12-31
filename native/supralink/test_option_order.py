import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

from color_menu import add_display_options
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
            "Tuning options", "Developers options"])
        self.assertEqual(self.contents(5200), ["Units", "Color coding", "Peak markers", "Fonts", "Trackday"])
        self.assertEqual(self.contents(5210), ["Warning limits", "Tire profile", "Shift lights"])

    def test_display_fonts_opens_two_native_choices_and_returns_to_display(self):
        generated, _ = app_with("Units")
        ET.SubElement(generated, "models")
        add_display_options(generated)
        order_options(generated)
        for app in (generated, self.app):
            display = app.find("hmiStates/hmiState[@id='5200']/components")
            button = display.find("button[@text='Fonts']")
            self.assertIsNotNone(button)
            action = app.find(f"actions/hmiAction[@id='{button.get('action')}']")
            state = app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
            self.assertEqual((state.get("id"), state.get("parentId")), ("5800", "5200"))
            rows = list(state.find("components"))
            self.assertEqual([(r.tag, r.get("text"), r.get("action"), r.get("model")) for r in rows], [
                ("radiobutton", "Standard", "5805", "5807"),
                ("radiobutton", "GT7 Bold", "5806", "5808")])
            for row in rows:
                self.assertIsNotNone(app.find(f"models/raBoolModel[@id='{row.get('model')}']"))
                self.assertIsNotNone(app.find(f"actions/raAction[@id='{row.get('action')}']"))
            for row in [button, *rows]:
                self.assertIsNotNone(app.find(f"models/raPreviewModel[@id='{row.get('previewModel')}']"))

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

    def test_platform_rows_expand_in_place_with_context_help(self):
        rows = self.app.find("hmiStates/hmiState[@id='5300']/components")
        self.assertIsNotNone(rows)
        self.assertEqual([r.get("text") for r in rows if r.tag == "radiobutton"],
                         ["Stock", "MHD+", "bootmod3", "MG Flasher"])
        self.assertLessEqual(len(rows), 60)
        current = -1
        counts = [0]*4
        for row in rows:
            if row.tag == "radiobutton":
                current += 1
            elif row.tag == "button":
                counts[current] += 1
                link = self.app.find(f"actions/hmiAction[@id='{row.get('action')}']")
                if link is not None:
                    self.assertEqual(self.app.find(f"hmiStates/hmiState[@id='{link.get('target')}']").get("parentId"), "5300")
            if row.tag != "label":
                self.assertIsNotNone(self.app.find(f"models/raPreviewModel[@id='{row.get('previewModel')}']"))
        self.assertEqual(counts, [0, 3, 5, 11])

    def test_refresh_rows_show_the_status_models_with_idle_prompts(self):
        rows = self.app.find("hmiStates/hmiState[@id='5300']/components")
        for refresh, model in (("Read current map", "4512"), ("Refresh current settings", "4712")):
            index = next(i for i, row in enumerate(rows) if row.get("text") == refresh)
            status = rows[index + 1]
            self.assertEqual((status.tag, status.get("model")), ("label", model))

    def test_developers_options_start_with_the_data_source(self):
        developers = self.app.find("hmiStates/hmiState[@id='4270']/components")
        self.assertEqual([row.get("text") for row in developers][:3],
                         ["Diagnostic connection", "Search for gateway", "Show STALE"])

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
