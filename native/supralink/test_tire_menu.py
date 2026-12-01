import unittest
from pathlib import Path
from xml.etree import ElementTree as ET
from tire_menu import add_tire_menus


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

    def test_shipped_widgets_match_generator_and_use_only_native_gauge_actions(self):
        skeleton = ET.fromstring("<pluginApp><actions/><models/><hmiStates>"
                                 "<hmiState id='100'><optionComponents/></hmiState>"
                                 "<hmiState id='102'><optionComponents/></hmiState>"
                                 "</hmiStates></pluginApp>")
        add_tire_menus(skeleton)
        ids = [n.get("id") for n in self.app.iter() if n.tag != "property" and "id" in n.attrib]
        self.assertEqual(len(ids), len(set(ids)))
        for group in ("actions", "models", "hmiStates"):
            for item in skeleton.findall(f"{group}/*"):
                if item.get("id") in ("100", "102"):
                    continue
                shipped = self.app.find(f"{group}/{item.tag}[@id='{item.get('id')}']")
                self.assertIsNotNone(shipped)
                self.assertEqual([(n.tag, n.attrib) for n in shipped.iter()],
                                 [(n.tag, n.attrib) for n in item.iter()])
        for gauge in skeleton.iter("gauge"):
            self.assertEqual(set(gauge.attrib), {"id", "text", "model", "changeAction", "action"})
        gauges = list(skeleton.iter("gauge"))
        for key in ("model", "action", "changeAction"):
            self.assertEqual(len({g.get(key) for g in gauges}), 16)
        for model in skeleton.iter("raGaugeModel"):
            self.assertEqual((model.get("min"), model.get("value"), model.get("max")),
                             ("0", "32767", "65534"))


if __name__ == "__main__":
    unittest.main()
