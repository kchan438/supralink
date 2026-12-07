import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

from value_menu import CHECKBOXES, add_value_checkboxes

PAYLOAD = Path(__file__).resolve().parents[2] / "installer/payload/BoostDeck"


class ValueMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "BoostDeck.xml").find("pluginApp")

    def test_checkboxes_follow_bar_colors(self):
        options = self.app.find("hmiStates/hmiState[@id='100']/optionComponents")
        texts = [item.get("text") for item in options]
        at = texts.index("Bar colors") + 1
        self.assertEqual(texts[at:at + 2], list(CHECKBOXES))
        boxes = [options.find(f"checkbox[@text='{name}']") for name in CHECKBOXES]
        for box in boxes:
            self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{box.get('model')}']"))
            self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{box.get('action')}']"))
        # plugin.cpp registers these ids.
        self.assertEqual([b.get("id") for b in boxes], ["3979", "3980"])
        self.assertEqual([b.get("action") for b in boxes], ["3981", "3982"])
        self.assertEqual([b.get("model") for b in boxes], ["3633", "3634"])

    def test_shipped_widgets_match_generator_with_unique_ids(self):
        ids = [n.get("id") for n in self.app.iter() if n.tag != "property" and "id" in n.attrib]
        self.assertEqual(len(ids), len(set(ids)))
        skeleton = ET.fromstring("<pluginApp><actions/><models/><hmiStates>"
                                 "<hmiState id='100'><optionComponents><button text='Units'/>"
                                 "</optionComponents></hmiState></hmiStates></pluginApp>")
        add_value_checkboxes(skeleton)
        added = skeleton.findall("actions/*") + skeleton.findall("models/*")
        added += skeleton.findall("hmiStates/hmiState/optionComponents/checkbox")
        self.assertEqual(len(added), 6)
        for item in added:
            shipped = self.app.find(f".//{item.tag}[@id='{item.get('id')}']")
            self.assertIsNotNone(shipped, item.get("id"))
            self.assertEqual(shipped.attrib, item.attrib)
        # Without Bar colors the checkboxes follow Units.
        texts = [i.get("text") for i in skeleton.find("hmiStates/hmiState/optionComponents")]
        self.assertEqual(texts, ["Units", *CHECKBOXES])


if __name__ == "__main__":
    unittest.main()
