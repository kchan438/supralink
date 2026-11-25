"""Check the existing synthetic ECU in memory, including a return to normal replies."""
import importlib.util
import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("supralink_fixture", ROOT / "native/supralink/fixture.py")
ecu = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ecu)


class SyntheticResponseTest(unittest.TestCase):
    def test_read_responses(self):
        cases = json.loads((ROOT / "tests/fixtures/ecu_responses.json").read_text())["cases"]
        for phase, address, request, expected in cases:
            with self.subTest(phase=phase, address=address, request=request):
                self.assertEqual(ecu.payload(int(address, 16), request, phase), bytes.fromhex(expected))
