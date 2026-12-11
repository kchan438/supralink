import re
import unittest
from pathlib import Path
from xml.etree import ElementTree as ET
from shift_menu import POINTS, add_shift_points


class ShiftMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root = Path(__file__).resolve().parents[2]
        cls.app = ET.parse(root / "installer/payload/SupraLink/SupraLink.xml").find("pluginApp")
        cls.plugin = (Path(__file__).with_name("plugin.cpp")).read_text(encoding="utf-8")
        cls.points = (Path(__file__).with_name("shift_points.h")).read_text(encoding="utf-8")

    def test_shift_lights_open_the_shift_points(self):
        menu = self.app.find("hmiStates/hmiState[@id='4410']")
        rows = list(menu.find("components"))
        # Shift points sits right below the RPM lights it sets up.
        self.assertEqual([r.get("text") for r in rows], ["RPM shift lights", "Shift points", "Flash for red alerts"])
        action = self.app.find(f"actions/hmiAction[@id='{rows[1].get('action')}']")
        points = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
        self.assertEqual((points.get("parentId"), points.get("text")), ("4410", "Shift points"))
        components = list(points.find("components"))
        # The summary label stays visible while the list fits six rows.
        self.assertLessEqual(len(components), 6)
        self.assertEqual([c.tag for c in components], ["label", "gauge", "gauge", "gauge", "button"])
        self.assertEqual(components[-1].get("text"), "Restore defaults")
        self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{components[-1].get('action')}']"))
        self.assertIsNotNone(self.app.find(f"models/raDataModel[@id='{components[0].get('model')}']"))
        gauges = components[1:4]
        self.assertEqual([g.get("text") for g in gauges], list(POINTS))
        for gauge in gauges:
            model = self.app.find(f"models/raGaugeModel[@id='{gauge.get('model')}']")
            self.assertEqual((model.get("min"), model.get("value"), model.get("max"), model.get("increment")),
                             ("0", "32767", "65534", "1"))
            self.assertNotEqual(gauge.get("action"), gauge.get("changeAction"))
            for event in ("action", "changeAction"):
                self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{gauge.get(event)}']"))
        for node in points.iter():
            self.assertTrue(all(ord(c) < 128 for c in node.get("text", "")))

    def test_plugin_binds_every_shift_point_event(self):
        menu = self.app.find("hmiStates/hmiState[@id='4440']")
        label = menu.find("components/label")
        self.assertIn(f"updateModel({label.get('model')}u", self.plugin)
        gauges = menu.findall("components/gauge")
        # SHIFT_POINT(i) binds change, press and focus by the first gauge's IDs.
        first = gauges[0]
        bound = re.search(r"shiftGauge<i,false> >; addHandler\((\d+)\+i,h\).*?"
                          r"shiftGauge<i,true> >; addHandler\((\d+)\+i,h\).*?"
                          r"shiftFocus<i> >; addHandler\((\d+)\+i,1,h\)", self.plugin, re.S)
        self.assertIsNotNone(bound)
        self.assertEqual(bound.groups(), (first.get("changeAction"), first.get("action"), first.get("id")))
        for i, gauge in enumerate(gauges):
            self.assertEqual((int(gauge.get("changeAction")), int(gauge.get("action")), int(gauge.get("id"))),
                             tuple(int(n) + i for n in bound.groups()))
        restore = menu.find("components/button")
        self.assertIn(f"restoreShiftPoints>;\n        addHandler({restore.get('action')},h)", self.plugin)
        self.assertIn("shiftPointsVisibility>;\n        addHandler(4440,11,h)", self.plugin)
        self.assertIn("shiftLightsFocus>;\n        addHandler(4410,1,h)", self.plugin)
        # The gauge titles are the names the summary line uses.
        self.assertIn('{{"{0}",2000,7000}},{{"{1}",2500,7500}},{{"{2}",2500,7500}}'.format(*POINTS), self.points)

    def test_shipped_widgets_match_generator_with_unique_ids(self):
        skeleton = ET.fromstring("<pluginApp><actions/><models/><hmiStates>"
                                 "<hmiState id='4410'><components><checkbox id='300'/></components></hmiState>"
                                 "</hmiStates></pluginApp>")
        add_shift_points(skeleton, skeleton.find("hmiStates/hmiState[@id='4410']"))
        ids = [n.get("id") for n in self.app.iter() if n.tag != "property" and "id" in n.attrib]
        self.assertEqual(len(ids), len(set(ids)))
        for group in ("actions", "models", "hmiStates"):
            for item in skeleton.findall(f"{group}/*"):
                if item.get("id") == "4410":
                    continue
                shipped = self.app.find(f"{group}/{item.tag}[@id='{item.get('id')}']")
                self.assertIsNotNone(shipped, item.get("id"))
                self.assertEqual([(n.tag, n.attrib) for n in shipped.iter()],
                                 [(n.tag, n.attrib) for n in item.iter()])
        button = skeleton.find("hmiStates/hmiState[@id='4410']/components/button")
        shipped = self.app.find(f"hmiStates/hmiState[@id='4410']/components/button[@id='{button.get('id')}']")
        self.assertEqual(shipped.attrib, button.attrib)


if __name__ == "__main__":
    unittest.main()
