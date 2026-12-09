import re
import tempfile
import unittest
from io import BytesIO
from pathlib import Path
from xml.etree import ElementTree as ET
from zipfile import ZipFile

from PIL import Image
from fullscreen_art import build


class RhmiArtworkTest(unittest.TestCase):
    def test_home_background_has_neutral_dial_without_position_frames(self):
        archive = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink/SupraLink_ALL_Images.zip"
        with ZipFile(archive) as images:
            self.assertIn("5101.png", images.namelist(), "missing metric Overview artwork")
            backgrounds = [Image.open(BytesIO(images.read(name))).convert("RGB")
                           for name in ("5100.png", "5101.png")]
            for background in backgrounds:
                for xy in ((197, 353), (44, 200)):
                    self.assertEqual(background.getpixel(xy), (13, 37, 45))
            # Both dials have the same physical sweep. The two nonzero positive
            # graduations, boost unit and oil caption all change with units.
            for box in ((165, 94, 229, 127), (254, 182, 300, 216),
                        (166, 214, 233, 255), (480, 116, 693, 145)):
                self.assertNotEqual(*(bg.crop(box).tobytes() for bg in backgrounds))
            ids = {int(Path(name).stem) for name in images.namelist()}
            self.assertFalse(ids.intersection(range(51000, 51092)))
            self.assertFalse(ids.intersection(range(55000, 55271)))

    def test_standard_and_fallback_art_layers_accept_pngs(self):
        xml = Path(__file__).resolve().parents[2] / "installer/payload/SupraLink/SupraLink.xml"
        app = ET.parse(xml).find("pluginApp")
        image_models = {m.get("id") for m in app.findall("models/raImageModel")}
        layers = app.findall("hmiStates/hmiState[@id='100']/components/image")
        self.assertTrue(layers)
        self.assertEqual({w.get("model") for w in layers} - image_models, set())

    def test_packed_sprite_is_a_decodable_png_including_transparency(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "SupraLink.xml").write_text('<pluginApp><hmiState id="100"/></pluginApp>')
            original = Image.new("RGBA", (3, 2))
            original.putdata([(15*i, 4*i, 8*i, 50*i) for i in range(6)])
            data = BytesIO()
            original.save(data, format="PNG")
            with ZipFile(root / "SupraLink_ALL_Images.zip", "w") as art:
                art.writestr("5100.png", data.getvalue())
            dest = root / "atlas.inc"
            build(root, dest)
            packed = dest.read_text().split("packed[]={", 1)[1].split("}", 1)[0]
            payload = bytes(map(int, re.findall(r"\d+", packed)))
            self.assertTrue(payload.startswith(b"\x89PNG\r\n\x1a\n"))
            with Image.open(BytesIO(payload)) as decoded:
                self.assertEqual(decoded.size, original.size)
                self.assertEqual(decoded.convert("RGBA").tobytes(), original.tobytes())


if __name__ == "__main__":
    unittest.main()
