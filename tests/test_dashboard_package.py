"""Exercise the two release commands against isolated dashboard payloads."""
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile


class DashboardPackageTest(unittest.TestCase):
    commands = ("package-dashboard.py", "package-windows.py")

    def setUp(self):
        root = Path(__file__).resolve().parents[1]
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        workspace = Path(temp.name)
        self.tools = workspace / "tools"
        self.tools.mkdir()
        for name in (*self.commands, "dashboard_payload.py"):
            shutil.copy(root / "tools" / name, self.tools / name)
        self.output = workspace / "build"
        self.payload = workspace / "BoostDeck"
        shutil.copytree(root / "installer/payload/BoostDeck", self.payload)

    def package(self, command):
        return subprocess.run(
            [sys.executable, str(self.tools / command), "--payload", str(self.payload)],
            capture_output=True, text=True,
        )

    def assertBothReject(self, message):
        for command in self.commands:
            with self.subTest(command=command):
                result = self.package(command)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(message, result.stderr)
        self.assertFalse(list(self.output.glob("*.zip")))

    def test_missing_swipe_widget_is_rejected(self):
        with ZipFile(self.payload / "BoostDeck_ALL_Widgets.zip", "w") as widgets:
            widgets.writestr("Unrelated.pbw", b"unused")
        self.assertBothReject("Dashboard widget database is missing SupraLinkBodySwipe.pbw")

    def test_layout_and_widget_database_must_agree(self):
        layout = self.payload / "BoostDeck.xml"
        layout.write_bytes(layout.read_bytes().replace(b'SupraLinkBodySwipe', b'UnusedWidget'))
        self.assertBothReject("Dashboard layout is missing the swipe widget")

    def test_old_native_plugin_cannot_ship_with_swipe_widget(self):
        dashboard = self.payload / "libBoostDeck.so"
        dashboard.write_bytes(dashboard.read_bytes().replace(
            b"SupraLink native CID gestures v1", b"SupraLink prior CID input method"))
        self.assertBothReject("Rebuild the SupraLink native dashboard with CID swipe support")

    def test_wrong_target_library_is_rejected(self):
        # Change e_machine from ARM to x86-64 while keeping all feature markers.
        with (self.payload / "libBoostDeck.so").open("r+b") as binary:
            binary.seek(18)
            binary.write(bytes((62, 0)))
        self.assertBothReject("architecture in libBoostDeck.so")

    def test_stale_dial_plugin_cannot_ship_with_live_arc_artwork(self):
        dashboard = self.payload / "libBoostDeck.so"
        dashboard.write_bytes(dashboard.read_bytes().replace(
            b"SupraLink live boost arc v1", b"SupraLink old boost lookup"))
        self.assertBothReject("Rebuild the SupraLink native dashboard with live boost arc")

    def test_incomplete_image_database_is_rejected(self):
        archive = self.payload / "BoostDeck_ALL_Images.zip"
        with ZipFile(archive) as images:
            background = images.read("5100.png")
        # A valid ZIP with the background but missing gauges and the footer.
        with ZipFile(archive, "w") as images:
            images.writestr("5100.png", background)
        self.assertBothReject("Dashboard image database is missing")

    def test_oversize_image_database_is_rejected(self):
        archive = self.payload / "BoostDeck_ALL_Images.zip"
        # ZIP allows a preamble; pad the intact artwork to the exact cutoff.
        data = archive.read_bytes()
        archive.write_bytes(bytes(1000 * 1024 - len(data)) + data)
        with ZipFile(archive) as images:
            self.assertIsNone(images.testzip())
        self.assertBothReject("Dashboard image database must be below 1000 KiB")

    def test_missing_dynamic_frame_is_rejected(self):
        archive = self.payload / "BoostDeck_ALL_Images.zip"
        original = self.payload.parent / "original-images.zip"
        archive.rename(original)
        # The metric face, bar modes, peak marker and fifth footer are selected by native
        # code. Each variant omits exactly one PNG.
        with ZipFile(original) as source:
            for frame in ("5101.png", "51493.png", "51543.png", "51891.png", "52004.png"):
                with self.subTest(frame=frame):
                    self.assertIn(frame, source.namelist())
                    with ZipFile(archive, "w") as images:
                        for info in source.infolist():
                            if info.filename != frame:
                                images.writestr(info.filename, source.read(info), compress_type=info.compress_type)
                    self.assertBothReject("Dashboard image database is missing " + frame)

    def test_snapshot_pair_must_match(self):
        # The checked-in legacy binaries are the starting point for these fixtures.
        collector = self.payload / "boostdeck-collector-qnx"
        dashboard = self.payload / "libBoostDeck.so"
        original_worker, original_dashboard = collector.read_bytes(), dashboard.read_bytes()
        # A normal bundled pair is accepted, including the original unmarked pair.
        result = self.package("package-dashboard.py")
        self.assertEqual(result.returncode, 0, result.stderr)
        (self.output / "SupraLink-Dashboard.zip").unlink()

        # Use synthetic markers with distinct versions irrespective of the current bundled ABI.
        original_worker = original_worker.replace(b"SupraLink snapshot ABI:", b"unused snapshot label:")
        original_dashboard = original_dashboard.replace(b"SupraLink snapshot ABI:", b"unused snapshot label:")
        marker = b"SupraLink snapshot ABI: "
        collector.write_bytes(original_worker + marker + b"987\n")
        dashboard.write_bytes(original_dashboard)
        self.assertBothReject("Snapshot ABI mismatch")
        dashboard.write_bytes(original_dashboard + marker + b"988\x00")
        self.assertBothReject("Snapshot ABI mismatch")
        dashboard.write_bytes(original_dashboard + marker + b"987\x00")
        result = self.package("package-dashboard.py")
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
