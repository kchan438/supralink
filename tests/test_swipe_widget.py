"""Check the native widget database as the plugin's gauge loader sees it."""
from io import BytesIO
from pathlib import Path
import unittest
from xml.etree import ElementTree
from zipfile import ZipFile

from native.supralink.swipe_widget import write_widget_db


class SwipeWidgetTest(unittest.TestCase):
    def test_generated_archive_matches_the_dashboard_resource(self):
        payload = Path(__file__).resolve().parents[1] / "installer/payload/BoostDeck"
        manifest = ElementTree.parse(payload / "BoostDeck.manifest")
        parameters = manifest.find("./config/parameters")
        database = parameters.findtext("WidgetDBFile").removeprefix("{pluginDir}/")
        description = parameters.findtext("DescFile").removeprefix("{pluginDir}/")
        dashboard = ElementTree.parse(payload / description)
        names = {gauge.attrib["widgetName"] for gauge in dashboard.iter("gauge")
                 if "widgetName" in gauge.attrib}
        self.assertEqual(names, {"SupraLinkBodySwipe"})

        generated = BytesIO()
        write_widget_db(generated)
        with ZipFile(generated) as archive:
            self.assertEqual(archive.namelist(), [name + ".pbw" for name in names])
            self.assertEqual(archive.infolist()[0].create_system, 0)
        self.assertEqual(generated.getvalue(), (payload / database).read_bytes())
