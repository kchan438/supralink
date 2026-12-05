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
        archive = Path(__file__).resolve().parents[2] / "installer/payload/BoostDeck/BoostDeck_ALL_Images.zip"
        with ZipFile(archive) as images:
            background = Image.open(BytesIO(images.read("5100.png"))).convert("RGB")
            # Bottom and left points on the 22-pixel track, in Home coordinates.
            for xy in ((197, 353), (44, 200)):
                self.assertEqual(background.getpixel(xy), (13, 37, 45))
            ids = {int(Path(name).stem) for name in images.namelist()}
            self.assertFalse(ids.intersection(range(51000, 51092)))
            self.assertFalse(ids.intersection(range(55000, 55271)))

    def test_standard_and_fallback_art_layers_accept_pngs(self):
        xml = Path(__file__).resolve().parents[2] / "installer/payload/BoostDeck/BoostDeck.xml"
        app = ET.parse(xml).find("pluginApp")
        image_models = {m.get("id") for m in app.findall("models/raImageModel")}
        for state in ("100", "102"):
            layers = app.findall(f"hmiStates/hmiState[@id='{state}']/components/image")
            self.assertTrue(layers)
            self.assertEqual({w.get("model") for w in layers} - image_models, set())

    def test_packed_sprite_is_a_decodable_png_including_transparency(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "BoostDeck.xml").write_text('<pluginApp><hmiState id="100"/>'
                                               '<hmiState id="102"/></pluginApp>')
            original = Image.new("RGBA", (3, 2))
            original.putdata([(15*i, 4*i, 8*i, 50*i) for i in range(6)])
            data = BytesIO()
            original.save(data, format="PNG")
            with ZipFile(root / "BoostDeck_ALL_Images.zip", "w") as art:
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
