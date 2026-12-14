import unittest
from pathlib import Path
from xml.etree import ElementTree as ET
from limit_menu import LIMITS, add_limit_menus
from option_order import folder_of, order_options


class LimitMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        payload = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink/SupraLink.xml"
        cls.app = ET.parse(payload).find("pluginApp")

    def target(self, state, text, group="components"):
        button = state.find(f"{group}/button[@text='{text}']")
        self.assertIsNotNone(button, text)
        action = self.app.find(f"actions/hmiAction[@id='{button.get('action')}']")
        child = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
        self.assertEqual(child.get("parentId"), state.get("id"))
        return child

    def summary(self, state):
        label = state.find("components/label")
        self.assertIsNotNone(self.app.find(f"models/raDataModel[@id='{label.get('model')}']"))
        return label.get("model")

    def test_options_open_the_limits_and_reset_the_peaks(self):
        home = self.app.find("hmiStates/hmiState[@id='100']")
        alerts = self.app.find(f"hmiStates/hmiState[@id='{folder_of('Warning limits')}']")
        limits = self.target(alerts, "Warning limits")
        models = {self.summary(limits)}
        self.assertIsNotNone(limits.find("components/button[@text='Restore defaults']"))
        gauges = []
        for title in ("Temperatures", "Oil pressure and ignition"):
            group = self.target(limits, title)
            # The summary label stays visible while the list fits six rows.
            components = list(group.find("components"))
            self.assertLessEqual(len(components), 6)
            self.assertEqual(components[0].tag, "label")
            models.add(self.summary(group))
            gauges += group.findall("components/gauge")
        self.assertEqual(len(models), 3)   # one summary line per list
        self.assertEqual([g.get("text") for g in gauges], list(LIMITS))
        for gauge in gauges:
            model = self.app.find(f"models/raGaugeModel[@id='{gauge.get('model')}']")
            self.assertEqual((model.get("min"), model.get("value"), model.get("max"), model.get("increment")),
                             ("0", "32767", "65534", "1"))
            self.assertNotEqual(gauge.get("action"), gauge.get("changeAction"))
            for event in ("action", "changeAction"):
                self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{gauge.get(event)}']"))
        reset = home.find("optionComponents/button[@text='Reset peak values']")
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{reset.get('action')}']"))
        # Native labels are single-byte text, and gauge titles fit their column.
        for state in self.app.iter("hmiState"):
            if state.get("id") in ("3900", "3901", "3902"):
                for node in state.iter():
                    self.assertTrue(all(ord(c) < 128 for c in node.get("text", "")))
        self.assertTrue(all(len(title) <= 17 for title in LIMITS))

    def test_shipped_widgets_match_generator_with_unique_ids(self):
        skeleton = ET.fromstring("<pluginApp><actions/><models/><hmiStates>"
                                 "<hmiState id='100'><optionComponents/></hmiState>"
                                 "</hmiStates></pluginApp>")
        add_limit_menus(skeleton)
        order_options(skeleton)
        # Options and the Alerts and limits folder also hold rows from other generators.
        shared = ("100", folder_of("Warning limits"))
        ids = [n.get("id") for n in self.app.iter() if n.tag != "property" and "id" in n.attrib]
        self.assertEqual(len(ids), len(set(ids)))
        for group in ("actions", "models", "hmiStates"):
            for item in skeleton.findall(f"{group}/*"):
                if item.get("id") in shared:
                    continue
                shipped = self.app.find(f"{group}/{item.tag}[@id='{item.get('id')}']")
                self.assertIsNotNone(shipped, item.get("id"))
                self.assertEqual([(n.tag, n.attrib) for n in shipped.iter()],
                                 [(n.tag, n.attrib) for n in item.iter()])
        for state in shared:
            for button in skeleton.find(f"hmiStates/hmiState[@id='{state}']")[0]:
                shipped = self.app.find(f"hmiStates/hmiState[@id='{state}']/*/button[@id='{button.get('id')}']")
                self.assertEqual(shipped.attrib, button.attrib)
        gauges = list(skeleton.iter("gauge"))
        for key in ("model", "action", "changeAction"):
            self.assertEqual(len({g.get(key) for g in gauges}), len(LIMITS))


if __name__ == "__main__":
    unittest.main()
