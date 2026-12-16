import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

from option_order import folder_of
from peak_menu import NAME

PAYLOAD = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink"


class PeakMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")

    def test_checkbox_stays_after_color_coding(self):
        options = self.app.find(f"hmiStates/hmiState[@id='{folder_of(NAME)}']/components")
        texts = [item.get("text") for item in options]
        self.assertEqual(texts[texts.index("Color coding") + 1], NAME)
        box = options.find(f"checkbox[@text='{NAME}']")
        self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{box.get('model')}']"))
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{box.get('action')}']"))
        # plugin.cpp registers these ids.
        self.assertEqual((box.get("id"), box.get("action"), box.get("model")), ("3983", "3984", "3635"))


if __name__ == "__main__":
    unittest.main()
