"""Exercise the final cross-check before uploading either test download."""
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from dashboard_payload import read_dashboard_payload
from verify_test_packages import verify_pair


class ExperimentalPackagesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.payload = read_dashboard_payload(root / "installer/payload/SupraLink")

    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.dashboard = Path(temp.name) / "dashboard.zip"
        self.portable = Path(temp.name) / "portable.zip"
        self.pack(self.dashboard, self.payload)
        self.pack(self.portable, self.payload)

    def pack(self, path, files, *, omit=None, replace=None):
        def pe(machine):
            header = bytearray(64)
            header[:2] = b"MZ"
            struct.pack_into("<I", header, 60, 64)
            return header + b"PE\0\0" + struct.pack("<H", machine)

        entries = {"payload/SupraLink/" + name: data for name, data in files.items()}
        if path == self.portable:
            entries["Open SupraLink Installer.cmd"] = (root / "windows/Open SupraLink Installer.cmd").read_bytes()
            embedded = b"".join(files.values()) + (root / "installer/payload/tools/gaugedeck-fileops").read_bytes()
            for folder, machine in (("x64", 0x8664), ("arm64", 0xaa64)):
                entries[folder + "/WebView2Loader.dll"] = pe(machine)
                entries[folder + "/SupraLinkInstaller.exe"] = pe(machine) + embedded
        entries.update(replace or {})
        with ZipFile(path, "w") as archive:
            for name, data in entries.items():
                if name != omit:
                    archive.writestr("SupraLink/" + name, data)

    def test_matching_payloads(self):
        verify_pair(self.dashboard, self.portable, self.payload)

    def test_a_second_dashboard_is_not_a_portable_installer(self):
        self.portable.write_bytes(self.dashboard.read_bytes())
        with self.assertRaises(ValueError):
            verify_pair(self.dashboard, self.portable, self.payload)

    def test_missing_portable_components(self):
        for name in ("Open SupraLink Installer.cmd", "x64/WebView2Loader.dll", "arm64/SupraLinkInstaller.exe"):
            with self.subTest(name=name):
                self.pack(self.portable, self.payload, omit=name)
                with self.assertRaises(ValueError):
                    verify_pair(self.dashboard, self.portable, self.payload)

    def test_mixed_or_damaged_portable_components(self):
        with ZipFile(self.portable) as archive:
            exe = archive.read("SupraLink/x64/SupraLinkInstaller.exe")
        for name, data in (("arm64/SupraLinkInstaller.exe", exe),
                           ("x64/SupraLinkInstaller.exe", exe[:-1]),
                           ("arm64/WebView2Loader.dll", b"MZ"),
                           ("Open SupraLink Installer.cmd", b"")):
            with self.subTest(name=name):
                self.pack(self.portable, self.payload, replace={name: data})
                with self.assertRaises(ValueError):
                    verify_pair(self.dashboard, self.portable, self.payload)

    def test_either_archive_can_be_stale(self):
        for path in (self.dashboard, self.portable):
            with self.subTest(path=path):
                self.pack(path, {**self.payload, "libSupraLink.so": b"old plugin"})
                with self.assertRaisesRegex(ValueError, "libSupraLink.so"):
                    verify_pair(self.dashboard, self.portable, self.payload)
                self.pack(path, self.payload)

    def test_same_stale_manifest_in_both_archives(self):
        stale = dict(self.payload)
        stale["SupraLink.manifest"] = (root / "native/plugin/SupraLink.manifest").read_bytes()
        self.pack(self.dashboard, stale)
        self.pack(self.portable, stale)
        with self.assertRaisesRegex(ValueError, "manifest"):
            verify_pair(self.dashboard, self.portable, stale)

    def test_matching_zips_with_wrong_plugin_hash(self):
        # Preserve the valid marker but change the plugin in both ZIPs and the source.
        stale = dict(self.payload)
        stale["libSupraLink.so"] += b"\0"
        self.pack(self.dashboard, stale)
        self.pack(self.portable, stale)
        with self.assertRaisesRegex(ValueError, "manifest"):
            verify_pair(self.dashboard, self.portable, stale)

    def test_dashboard_must_only_contain_the_payload(self):
        with ZipFile(self.dashboard, "a") as archive:
            archive.writestr("unrelated.txt", "unexpected")
        with self.assertRaises(ValueError):
            verify_pair(self.dashboard, self.portable, self.payload)


if __name__ == "__main__":
    unittest.main()
