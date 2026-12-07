import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

from peak_menu import NAME, add_peak_checkbox

PAYLOAD = Path(__file__).resolve().parents[2] / "installer/payload/BoostDeck"


class PeakMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "BoostDeck.xml").find("pluginApp")

    def test_checkbox_follows_colored_values(self):
        options = self.app.find("hmiStates/hmiState[@id='100']/optionComponents")
        texts = [item.get("text") for item in options]
        self.assertEqual(texts[texts.index("Colored values") + 1], NAME)
        box = options.find(f"checkbox[@text='{NAME}']")
        self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{box.get('model')}']"))
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{box.get('action')}']"))
        # plugin.cpp registers these ids.
        self.assertEqual((box.get("id"), box.get("action"), box.get("model")), ("3983", "3984", "3635"))

    def test_shipped_widgets_match_generator_with_unique_ids(self):
        ids = [n.get("id") for n in self.app.iter() if n.tag != "property" and "id" in n.attrib]
        self.assertEqual(len(ids), len(set(ids)))
        skeleton = ET.fromstring("<pluginApp><actions/><models/><hmiStates>"
                                 "<hmiState id='100'><optionComponents><button text='Units'/>"
                                 "</optionComponents></hmiState></hmiStates></pluginApp>")
        add_peak_checkbox(skeleton)
        added = skeleton.findall("actions/*") + skeleton.findall("models/*")
        added += skeleton.findall("hmiStates/hmiState/optionComponents/checkbox")
        self.assertEqual(len(added), 3)
        for item in added:
            shipped = self.app.find(f".//{item.tag}[@id='{item.get('id')}']")
            self.assertIsNotNone(shipped, item.get("id"))
            self.assertEqual(shipped.attrib, item.attrib)
        # Without the other display options the checkbox follows Units.
        texts = [i.get("text") for i in skeleton.find("hmiStates/hmiState/optionComponents")]
        self.assertEqual(texts, ["Units", NAME])


if __name__ == "__main__":
    unittest.main()
