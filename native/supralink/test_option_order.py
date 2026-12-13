import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

from option_order import OPTIONS, order_options

PAYLOAD = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink"


def app_with(*names):
    app = ET.fromstring("<pluginApp><hmiStates><hmiState id='100'><optionComponents/></hmiState></hmiStates></pluginApp>")
    options = app.find("hmiStates/hmiState/optionComponents")
    for name in names:
        ET.SubElement(options, "button", text=name)
    return app, options


class OptionOrderTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")

    def test_options_go_from_the_view_to_limits_to_developer_settings(self):
        options = self.app.find("hmiStates/hmiState[@id='100']/optionComponents")
        self.assertEqual([row.get("text") for row in options], [
            "SupraLink on full screen", "Units", "Color coding", "Peak markers", "Reset peak values",
            "Warning limits", "Tire profile", "Shift lights", "MHD+ controls", "Bootmod3 controls",
            "MG Flasher controls", "Developers options"])

    def test_developers_options_start_with_the_data_source(self):
        developers = self.app.find("hmiStates/hmiState[@id='4270']/components")
        self.assertEqual([row.get("text") for row in developers][:2], ["Diagnostic connection", "Show STALE"])

    def test_unlisted_row_fails_and_missing_row_is_skipped(self):
        app, options = app_with("Developers options", "Units", "SupraLink on full screen")
        order_options(app)
        self.assertEqual([row.get("text") for row in options],
                         ["SupraLink on full screen", "Units", "Developers options"])
        app, _ = app_with("Units", "Something new")
        with self.assertRaisesRegex(ValueError, "Something new"):
            order_options(app)
        self.assertEqual(len(set(OPTIONS)), len(OPTIONS))


if __name__ == "__main__":
    unittest.main()
