import unittest
from pathlib import Path
from xml.etree import ElementTree as ET


class TireMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        payload = Path(__file__).resolve().parents[2] / "installer/payload/BoostDeck/BoostDeck.xml"
        cls.app = ET.parse(payload).find("pluginApp")

    def target(self, state, text, group="components"):
        button = state.find(f"{group}/button[@text='{text}']")
        self.assertIsNotNone(button, text)
        action = self.app.find(f"actions/hmiAction[@id='{button.get('action')}']")
        child = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
        self.assertEqual(child.get("parentId"), state.get("id"))
        return child

    def check_gauges(self, state, names):
        gauges = state.findall("components/gauge")
        self.assertEqual([g.get("text") for g in gauges], names)
        for gauge in gauges:
            model = self.app.find(f"models/raGaugeModel[@id='{gauge.get('model')}']")
            self.assertEqual(model.get("increment"), "1")
            self.assertNotEqual(gauge.get("action"), gauge.get("changeAction"))
            for event in ("action", "changeAction"):
                self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{gauge.get(event)}']"))

    def test_both_dashboards_open_rotary_editors_and_return_to_the_origin(self):
        for view in (100, 102):
            home = self.app.find(f"hmiStates/hmiState[@id='{view}']")
            temp = self.target(home, "Tire temperature", "optionComponents")
            self.check_gauges(temp, ["Cold", "Hot"])
            self.check_gauges(self.target(temp, "Warm"), ["Warm starts", "Hot starts"])
            pressure = self.target(home, "Tire pressure", "optionComponents")
            self.assertEqual([b.get("text") for b in pressure.findall("components/radiobutton")],
                             ["Off", "Cold", "Warmed up"])
            for axle in ("Front axle", "Rear axle"):
                axle_state = self.target(pressure, axle)
                self.check_gauges(axle_state, ["Low", "High"])
                self.assertIsNotNone(axle_state.find("components/button[@text='Clear range']"))
        labels = {node.get("text") for node in self.app.iter()}
        self.assertTrue({"Save", "Tire profile", "Warming"}.isdisjoint(labels))


if __name__ == "__main__":
    unittest.main()
