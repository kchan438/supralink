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
        self.payload = workspace / "SupraLink"
        shutil.copytree(root / "installer/payload/SupraLink", self.payload)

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

    def test_archive_installs_into_independent_plugin_directory(self):
        result = self.package("package-dashboard.py")
        self.assertEqual(result.returncode, 0, result.stderr)
        with ZipFile(self.output / "SupraLink-Dashboard.zip") as archive:
            prefix = "SupraLink/payload/SupraLink/"
            self.assertEqual(set(archive.namelist()), {prefix + name for name in (
                "SupraLink.manifest", "SupraLink.xml", "SupraLink_ALL_Images.zip",
                "libSupraLink.so", "supralink-collector-qnx")})

    def test_wrong_target_library_is_rejected(self):
        # Change e_machine from ARM to x86-64 while keeping all feature markers.
        with (self.payload / "libSupraLink.so").open("r+b") as binary:
            binary.seek(18)
            binary.write(bytes((62, 0)))
        self.assertBothReject("architecture in libSupraLink.so")

    def test_utf8_manifest_with_byte_order_mark(self):
        manifest = self.payload / "SupraLink.manifest"
        manifest.write_bytes(b"\xef\xbb\xbf" + manifest.read_bytes())
        result = self.package("package-dashboard.py")
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_incomplete_or_ambiguous_manifest_is_rejected(self):
        manifest = self.payload / "SupraLink.manifest"
        original = manifest.read_text()
        for old, new in (
            ("<type>App</type>", ""), ("<type>App</type>", "<type>Library</type>"),
            ("<type>Etch</type>", ""), ("<type>Etch</type>", "<type>Other</type>"),
            ("<id>243</id>", "<id>243</id><id>242</id>"),
            ("<dependencies>", "<dependencies/><dependencies>"),
            ("<pluginAppConnector>", "<pluginAppConnector/><pluginAppConnector>"),
            ("<type>App</type>", "<type>App<extra/></type>"),
            ("<autoStart>yes</autoStart>", "<autoStart>no</autoStart>"),
            ("<asyncCallbacks>yes</asyncCallbacks>", ""),
        ):
            with self.subTest(old=old, new=new):
                self.assertIn(old, original)
                manifest.write_text(original.replace(old, new, 1))
                self.assertBothReject("Expected the SupraLink plugin manifest")

    def test_stale_dial_plugin_cannot_ship_with_live_arc_artwork(self):
        dashboard = self.payload / "libSupraLink.so"
        dashboard.write_bytes(dashboard.read_bytes().replace(
            b"SupraLink live boost arc v1", b"SupraLink old boost lookup"))
        self.assertBothReject("Rebuild the SupraLink native dashboard with live boost arc")

    def test_incomplete_image_database_is_rejected(self):
        archive = self.payload / "SupraLink_ALL_Images.zip"
        with ZipFile(archive) as images:
            background = images.read("5100.png")
        # A valid ZIP with the background but missing gauges and the footer.
        with ZipFile(archive, "w") as images:
            images.writestr("5100.png", background)
        self.assertBothReject("Dashboard image database is missing")

    def test_oversize_image_database_is_rejected(self):
        archive = self.payload / "SupraLink_ALL_Images.zip"
        # ZIP allows a preamble; pad the intact artwork to the exact cutoff.
        data = archive.read_bytes()
        archive.write_bytes(bytes(1000 * 1024 - len(data)) + data)
        with ZipFile(archive) as images:
            self.assertIsNone(images.testzip())
        self.assertBothReject("Dashboard image database must be below 1000 KiB")

    def test_missing_dynamic_frame_is_rejected(self):
        archive = self.payload / "SupraLink_ALL_Images.zip"
        original = self.payload.parent / "original-images.zip"
        archive.rename(original)
        # Both the peak boost marker and selected G-meter footer are
        # referenced by native code only. Each variant omits exactly one PNG.
        with ZipFile(original) as source:
            for frame in ("51891.png", "52005.png"):
                with self.subTest(frame=frame):
                    self.assertIn(frame, source.namelist())
                    with ZipFile(archive, "w") as images:
                        for info in source.infolist():
                            if info.filename != frame:
                                images.writestr(info.filename, source.read(info), compress_type=info.compress_type)
                    self.assertBothReject("Dashboard image database is missing " + frame)

    def test_snapshot_pair_must_match(self):
        # The checked-in legacy binaries are the starting point for these fixtures.
        collector = self.payload / "supralink-collector-qnx"
        dashboard = self.payload / "libSupraLink.so"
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
