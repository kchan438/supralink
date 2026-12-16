import unittest
from io import BytesIO
from pathlib import Path
from xml.etree import ElementTree as ET
from zipfile import ZipFile

from PIL import Image

from bar_menu import MODES
from color_menu import add_display_options
from option_order import folder_of, order_options

PAYLOAD = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink"
BLUE, GREEN, RED, WHITE = (0x00, 0xA9, 0xFA), (0x00, 0xF5, 0x3A), (0xFF, 0x39, 0x3E), (0xFA, 0xFA, 0xFA)
FIRST = {"Fill": 51400, "All zones": 51450, "Active zone": 51500}


class BarMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = ET.parse(PAYLOAD / "SupraLink.xml").find("pluginApp")
        with ZipFile(PAYLOAD / "SupraLink_ALL_Images.zip") as images:
            cls.images = {}
            for name in MODES:
                for j in range(44):
                    data = images.read(f"{FIRST[name] + j}.png")
                    cls.images[name, j] = Image.open(BytesIO(data)).convert("RGBA")

    def pixel(self, mode, frame, x):
        # Middle row of the 12 px track (resources.py draws it at y 4..15).
        r, g, b, a = self.images[mode, frame].getpixel((x, 10))
        return (r, g, b) if a == 255 else None

    def test_color_coding_opens_bar_choices_and_returns_to_color_coding(self):
        home = self.app.find(f"hmiStates/hmiState[@id='{folder_of('Color coding')}']")
        options = home.find("components")
        names = [row.get("text") for row in options]
        self.assertEqual(names[names.index("Units") + 1:names.index("Units") + 3],
                         ["Color coding", "Peak markers"])
        group = options.find("button[@text='Color coding']")
        open_group = self.app.find(f"actions/hmiAction[@id='{group.get('action')}']")
        colors = self.app.find(f"hmiStates/hmiState[@id='{open_group.get('target')}']")
        self.assertEqual(colors.get("parentId"), home.get("id"))
        self.assertEqual([row.get("text") for row in colors.find("components")],
                         ["Colored values", "Bar colors"])
        button = colors.find("components/button[@text='Bar colors']")
        action = self.app.find(f"actions/hmiAction[@id='{button.get('action')}']")
        state = self.app.find(f"hmiStates/hmiState[@id='{action.get('target')}']")
        self.assertEqual((state.get("parentId"), state.get("text")),
                         (colors.get("id"), "Bar colors"))
        radios = state.findall("components/radiobutton")
        self.assertEqual([r.get("text") for r in radios], list(MODES))
        for radio in radios:
            self.assertIsNotNone(self.app.find(f"models/raBoolModel[@id='{radio.get('model')}']"))
            self.assertIsNotNone(self.app.find(f"actions/raAction[@id='{radio.get('action')}']"))
        # plugin.cpp registers these ids.
        self.assertEqual([r.get("action") for r in radios], ["3976", "3977", "3978"])
        self.assertEqual([r.get("model") for r in radios], ["3630", "3631", "3632"])
        self.assertEqual(state.get("id"), "3970")

    def test_focused_color_controls_have_distinct_native_help_previews(self):
        names = ("Color coding", "Colored values", "Bar colors", "Fill", "All zones", "Active zone")
        explanations = set()
        opening = {}
        for name in names:
            with self.subTest(row=name):
                row = next(n for n in self.app.iter() if n.get("text") == name
                           and n.tag in ("button", "checkbox", "radiobutton"))
                preview = self.app.find(f"models/raPreviewModel[@id='{row.get('previewModel')}']")
                self.assertIsNotNone(preview, name)
                state = self.app.find(f"hmiStates/hmiState[@id='{preview.get('previewState')}']")
                self.assertIsNotNone(state, name)
                lines = [n.get("text", "") for n in state.findall("components/label")]
                self.assertTrue(all(lines) and lines, name)
                self.assertLessEqual(len(lines), 4)
                for line in lines:
                    self.assertLessEqual(len(line), 20, (name, line))
                opening[name] = lines[:2]
                explanation = " ".join(lines)
                self.assertNotEqual(explanation, name)
                explanations.add(explanation)
        self.assertEqual(len(explanations), len(names))
        self.assertEqual(opening["Colored values"], opening["Color coding"])
        self.assertEqual(opening["Bar colors"], opening["Color coding"])

    def test_shipped_widgets_match_generator_with_unique_ids(self):
        ids = [n.get("id") for n in self.app.iter() if n.tag != "property" and "id" in n.attrib]
        self.assertEqual(len(ids), len(set(ids)))
        skeleton = ET.fromstring("<pluginApp><actions/><models/><hmiStates>"
                                 "<hmiState id='100'><optionComponents><button text='Units'/></optionComponents></hmiState>"
                                 "</hmiStates></pluginApp>")
        add_display_options(skeleton)
        order_options(skeleton)
        for group in ("actions", "models", "hmiStates"):
            for item in skeleton.findall(f"{group}/*"):
                # Options and the Display folder also hold rows from other generators.
                if item.get("id") in ("100", folder_of("Units")):
                    continue
                shipped = self.app.find(f"{group}/{item.tag}[@id='{item.get('id')}']")
                self.assertIsNotNone(shipped, item.get("id"))
                self.assertEqual([(n.tag, n.attrib) for n in shipped.iter()],
                                 [(n.tag, n.attrib) for n in item.iter()])

    def test_each_mode_has_its_own_home_frames(self):
        cold, normal, hot = 20, 100, 200
        # Frame 0: no reading.
        self.assertNotIn(self.pixel("Fill", 0, normal), (BLUE, GREEN, RED))
        self.assertEqual([self.pixel("All zones", 0, x) for x in (cold, normal, hot)], [BLUE, GREEN, RED])
        self.assertNotIn(self.pixel("Active zone", 0, hot), (BLUE, GREEN, RED))
        # Frame 38: a hot reading near the right end of the bar.
        self.assertEqual(self.pixel("Fill", 38, normal), RED)
        self.assertEqual([self.pixel("All zones", 38, x) for x in (cold, normal, hot)], [BLUE, GREEN, RED])
        self.assertNotIn(self.pixel("Active zone", 38, normal), (GREEN, RED))
        self.assertEqual(self.pixel("Active zone", 38, 205), RED)
        # Frame 5: a cold reading; Active zone lights only the cold zone.
        self.assertEqual(self.pixel("Active zone", 5, 10), BLUE)
        self.assertNotIn(self.pixel("Active zone", 5, normal), (GREEN,))
        # Every reading has a white tick; outside Fill it has a dark edge.
        for mode in MODES:
            for frame in range(1, 44):
                row = [self.pixel(mode, frame, x) for x in range(213)]
                self.assertEqual(row.count(WHITE), 3, (mode, frame))
                if mode != "Fill":
                    tick = row.index(WHITE)
                    self.assertNotIn(row[tick - 1], (BLUE, GREEN, RED, WHITE))
                    self.assertNotIn(row[tick + 3], (BLUE, GREEN, RED, WHITE))


if __name__ == "__main__":
    unittest.main()
