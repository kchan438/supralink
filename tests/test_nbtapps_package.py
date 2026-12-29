"""Check SupraLink's NBTApps package: its manifest, its hooks and the build command."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from dashboard_payload import DASHBOARD_FILES, native_stamp  # noqa: E402


class Manifest(unittest.TestCase):
    def test_places_the_dashboard_in_its_own_plugin_folder(self):
        manifest = json.loads((root / "nbtapps/manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["id"], "com.github.kchan438.supralink")
        # ${var_plugins} needs agent 1.6.0, and nbtpkg.py refuses it without this range.
        self.assertEqual(manifest["requires"]["agent"], ">=1.6.0")
        install = manifest["install"]
        self.assertEqual(install["reboot"], "hmi-restart")
        files = {entry["src"]: entry for entry in install["files"]}
        self.assertEqual(set(files), {"payload/SupraLink/" + name for name in DASHBOARD_FILES})
        for src, entry in files.items():
            name = src.rsplit("/", 1)[1]
            self.assertEqual(entry["dest"], "${var_plugins}/SupraLink/" + name)
            self.assertEqual(entry["mode"], "0755" if name == "supralink-collector-qnx" else "0644")
        self.assertEqual(set(install["hooks"]), {"preInstall", "preRemove"})
        for hook in install["hooks"].values():
            script = (root / "nbtapps" / hook["script"]).read_bytes()
            self.assertNotIn(b"\r", script)


class Hooks(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.unit = Path(temp.name) / "unit"
        self.plugins = self.unit / "var/opt/hmi/data/ID5/Plugins"
        self.plugins.mkdir(parents=True)
        self.uname = self.write("bin/uname", "#!/bin/sh\necho QNX\n")
        self.uname.chmod(0o755)
        self.screen("Screen 0\n  resolution: x=1280, y=480\n")

    def write(self, path, text):
        target = self.unit / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")
        return target

    def screen(self, output):
        tool = self.write("opt/sys/bin/LayerManagerControl", "#!/bin/sh\ncat <<'EOF'\n" + output + "EOF\n")
        tool.chmod(0o755)

    def run_hook(self, name, action="install"):
        env = {"PATH": str(self.unit / "bin") + os.pathsep + os.environ["PATH"], "NBT_ACTION": action, "SUPRALINK_TEST_ROOT": str(self.unit),
               "NBT_VAR_PLUGINS_DIR": str(self.plugins)}
        return subprocess.run(["sh", str(root / "nbtapps/scripts" / name)], env=env, capture_output=True, text=True)

    def assertRefused(self, message):
        result = self.run_hook("pre-install.sh")
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertIn(message, result.stdout)

    def test_refuses_linux_even_on_a_matching_display(self):
        self.uname.write_text("#!/bin/sh\necho Linux\n")
        self.assertRefused("requires NBT Evo on QNX")
        self.assertNotEqual(self.run_hook("pre-install.sh", "upgrade").returncode, 0)
        self.uname.write_text("#!/bin/sh\nexit 1\n")
        self.assertRefused("Could not identify")

    def test_installs_with_a_1280_by_480_display(self):
        result = self.run_hook("pre-install.sh")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(result.stdout, "")
        self.assertEqual(self.run_hook("pre-install.sh", "upgrade").returncode, 0)

    def test_installs_on_any_idrive_6_software(self):
        # The hook reads neither the software version nor the framework libraries.
        self.write("opt/sys/etc/nbt_version.txt", "BuildVersion=NBTevo_S19322I\n")
        self.write("opt/hmi/ID5/lib/libAppFramework.A.so", "x" * 1234)
        result = self.run_hook("pre-install.sh")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(result.stdout, "")

    def test_refuses_another_display(self):
        self.screen("  resolution: x=1920, y=720\n")
        self.assertRefused("this head unit reports 1920 x 720")

    def test_installs_when_the_display_cannot_be_read(self):
        (self.unit / "opt/sys/bin/LayerManagerControl").unlink()
        result = self.run_hook("pre-install.sh")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("display size could not be read", result.stdout)

    def test_installs_next_to_boostdeck(self):
        layout = self.plugins / "BoostDeck/BoostDeck.xml"
        layout.parent.mkdir()
        layout.write_text('<pluginApps><pluginApp text="BoostDeck"/></pluginApps>', encoding="utf-8")
        self.assertEqual(self.run_hook("pre-install.sh").returncode, 0)

    def test_refuses_an_older_supralink_in_the_boostdeck_folder(self):
        layout = self.plugins / "BoostDeck/BoostDeck.xml"
        layout.parent.mkdir()
        layout.write_text('<pluginApps>\n<pluginApp applicationType="VehicleInformation" text="SupraLink">',
                          encoding="utf-8")
        self.assertRefused("an older SupraLink is installed")

    def test_tuning_choices_survive_upgrade_and_reinstall(self):
        folder = self.plugins / "SupraLink"
        manifest = json.loads((root / "nbtapps/manifest.json").read_text(encoding="utf-8"))
        settings = {"tuning-suite": b"\x03\0\0\0", "mg-flasher-profile": b"MGF73 GEN2\n",
                    "tuning-preferences": b"\x05\0\0\0"}
        for step, action in enumerate(("install", "upgrade", "install")):
            self.assertEqual(self.run_hook("pre-install.sh", action).returncode, 0)
            folder.mkdir(exist_ok=True)
            for entry in manifest["install"]["files"]:
                (folder / Path(entry["dest"]).name).write_bytes(b"dashboard data")
            for name, data in settings.items():
                path = folder / name
                if step == 0:
                    self.assertFalse(path.exists())
                    path.write_bytes(data)
                else:
                    self.assertEqual(path.read_bytes(), data)

    def test_removal_takes_the_settings_and_leaves_the_rest(self):
        folder = self.plugins / "SupraLink"
        folder.mkdir()
        settings = ["tire-profile", "supralink.prefs", "supralink.prefs.tmp", "warning-limits", "bar-colors",
                    "value-display.tmp", "peak-markers", "shift-points", "head-unit-stats",
                    "free-notice", "free-notice.tmp", "gateway-ip.txt", "tuning-suite", "mg-flasher-profile",
                    "tuning-preferences", "tuning-suite.tmp", "mg-flasher-profile.tmp", "tuning-preferences.tmp"]
        for name in [*settings, "libSupraLink.so", "notes"]:
            (folder / name).write_text("x", encoding="utf-8")
        self.assertEqual(self.run_hook("pre-remove.sh", "upgrade").returncode, 0)
        self.assertEqual(len(list(folder.iterdir())), len(settings) + 2)
        self.assertEqual(self.run_hook("pre-remove.sh", "remove").returncode, 0)
        self.assertEqual(sorted(path.name for path in folder.iterdir()), ["libSupraLink.so", "notes"])

    def test_removal_does_not_follow_a_linked_folder(self):
        elsewhere = self.unit / "elsewhere"
        elsewhere.mkdir()
        (elsewhere / "tire-profile").write_text("x", encoding="utf-8")
        (self.plugins / "SupraLink").symlink_to(elsewhere)
        self.assertEqual(self.run_hook("pre-remove.sh", "remove").returncode, 0)
        self.assertTrue((elsewhere / "tire-profile").exists())


FAKE_NBTPKG = r'''
import json, os, sys
command, path = sys.argv[1], sys.argv[2]
if command == "build":
    manifest = json.load(open(os.path.join(path, "manifest.json")))
    files = {}
    for folder, _, names in os.walk(path):
        for name in names:
            full = os.path.join(folder, name)
            files[os.path.relpath(full, path).replace(os.sep, "/")] = open(full, "rb").read().decode("latin-1")
    out = os.path.join(sys.argv[4], "%s-%s.nbtpkg" % (manifest["id"], manifest["version"]))
    json.dump({"argv": sys.argv[1:], "files": files}, open(out, "w"))
else:
    print("verified", " ".join(sys.argv[1:]))
'''


class Build(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.temp = Path(temp.name)
        tool = self.temp / "nbtapps/headunit/tools/nbtpkg.py"
        tool.parent.mkdir(parents=True)
        tool.write_text(FAKE_NBTPKG, encoding="utf-8")
        self.output = self.temp / "out"
        self.checkout = self.temp / "checkout"
        tools = self.checkout / "tools"
        tools.mkdir(parents=True)
        for name in ("package-nbtapps.py", "dashboard_payload.py"):
            shutil.copy2(root / "tools" / name, tools / name)
        shutil.copytree(root / "nbtapps", self.checkout / "nbtapps")
        self.payload = self.checkout / "build/native/SupraLink"
        self.build_script = tools / "build-native.sh"
        self.build_script.write_text(
            "set -e\nmkdir -p build/native\ncp -R fixture build/native/SupraLink\n"
            "cp fixture.sha256 build/native/native.sha256\n")
        fixture = self.checkout / "fixture"
        shutil.copytree(root / "installer/payload/SupraLink", fixture)
        files = {name: (fixture / name).read_bytes() for name in DASHBOARD_FILES}
        (self.checkout / "fixture.sha256").write_text(native_stamp(self.checkout, files))

    def build(self, *arguments):
        return subprocess.run([sys.executable, str(self.checkout / "tools/package-nbtapps.py"), "--nbtapps",
                               str(self.temp / "nbtapps"), "--output", str(self.output), "--commit", "a" * 40,
                               "--released", "2026-12-07", *arguments], capture_output=True, text=True)

    def test_stages_the_payload_hooks_and_record(self):
        result = self.build("--version", "0.2.0-test.1", "--note", "Own plugin folder and connector 130")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("verify", result.stdout)
        self.assertIn("--unsigned", result.stdout)
        archive = "com.github.kchan438.supralink-0.2.0-test.1.nbtpkg"
        package = json.loads((self.output / archive).read_text())
        files = package["files"]
        self.assertEqual(json.loads(files["manifest.json"])["version"], "0.2.0-test.1")
        payload = self.payload
        for name in DASHBOARD_FILES:
            self.assertEqual(files["payload/SupraLink/" + name].encode("latin-1"), (payload / name).read_bytes())
        self.assertIn("scripts/pre-install.sh", files)
        self.assertIn("scripts/pre-remove.sh", files)
        self.assertEqual(len(files), len(DASHBOARD_FILES) + 3)
        record = json.loads((self.output / "nbtpkg-record.json").read_text(encoding="utf-8"))
        self.assertEqual(record["id"], "com.github.kchan438.supralink")
        self.assertEqual(record["version"], "0.2.0-test.1")
        self.assertEqual(record["record"]["url"], "https://github.com/kchan438/supralink/releases/download/"
                         "v0.2.0-test.1/" + archive)
        self.assertEqual(record["record"]["notes"], ["Own plugin folder and connector 130"])
        self.assertEqual(record["record"]["source"], {"repo": "https://github.com/kchan438/supralink",
                                                      "commit": "a" * 40})
        self.assertEqual(len(record["record"]["sha256"]), 64)

    def test_unsigned_build_without_a_native_stamp_is_rejected(self):
        self.build_script.write_text("mkdir -p build/native && cp -R fixture build/native/SupraLink\n")
        result = self.build("--version", "0.2.0")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Outdated local native payload", result.stderr)
        self.assertFalse(self.output.exists())

    def test_failed_build_cannot_package_old_binaries(self):
        bundled = self.checkout / "installer/payload/SupraLink"
        bundled.parent.mkdir(parents=True)
        shutil.copytree(self.checkout / "fixture", bundled)
        shutil.copytree(self.checkout / "fixture", self.payload)
        self.build_script.write_text("exit 1\n")
        result = self.build("--version", "0.2.0")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("build-native.sh", result.stderr)
        self.assertFalse(self.output.exists())

    def test_signs_with_the_authors_key(self):
        key = self.temp / "supralink.key"
        key.write_text("seed\n", encoding="utf-8")
        result = self.build("--version", "0.2.0", "--key", str(key))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("--key " + str(self.temp / "supralink.pub"), result.stdout)
        package = json.loads((self.output / "com.github.kchan438.supralink-0.2.0.nbtpkg").read_text())
        self.assertEqual(package["argv"][-2:], ["--key", str(key)])

    def test_refuses_a_version_nbtapps_does_not_take(self):
        result = self.build("--version", "v0.2")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("not a version NBTApps takes", result.stderr)
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
