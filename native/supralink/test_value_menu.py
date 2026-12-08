import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

PAYLOAD = Path(__file__).resolve().parents[2] / "installer/payload/BoostDeck"


class ValueMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "BoostDeck.xml").find("pluginApp")

    def test_stale_and_color_checkboxes_keep_their_actions_in_their_submenus(self):
        options = self.app.find("hmiStates/hmiState[@id='100']/optionComponents")
        self.assertIsNone(options.find("checkbox[@text='Colored values']"))
        colors = self.app.find("hmiStates/hmiState[@text='Color coding']/components")
        self.assertIsNotNone(colors)
        self.assertIsNone(options.find("checkbox[@text='Show STALE']"))
        developer = self.app.find("hmiStates/hmiState[@text='Developers options']/components")
        self.assertIsNotNone(developer)
        boxes = [developer.find("checkbox[@text='Show STALE']"),
                 colors.find("checkbox[@text='Colored values']")]
        for box in boxes:
            self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{box.get('model')}']"))
            self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{box.get('action')}']"))
        # plugin.cpp registers these ids.
        self.assertEqual([b.get("id") for b in boxes], ["3979", "3980"])
        self.assertEqual([b.get("action") for b in boxes], ["3981", "3982"])
        self.assertEqual([b.get("model") for b in boxes], ["3633", "3634"])


if __name__ == "__main__":
    unittest.main()
