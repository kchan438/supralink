"""Run the collector's one-shot --mg mode with iDriveDeck's MG Flasher worker tests.

Adapted from iDriveDeck (source/native/tests/test_drive_apps.py at 9c947a5,
MIT License, ID6 Apps contributors). The simulated gateway checks requests,
including that a busy reply never causes an automatic second write.

Usage: python3 test_mg_worker.py <host-worker>
"""
from contextlib import ExitStack
from pathlib import Path
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import unittest

WORKER = None
GATEWAY = "ENET and MOST unavailable.\n"


def frame(ctrl, body):
    return struct.pack(">IH", len(body), ctrl) + body


def exact(conn, n):
    out = b""
    while len(out) < n:
        data = conn.recv(n - len(out))
        if not data:
            raise EOFError
        out += data
    return out


def environment(fake=None):
    env = dict(os.environ)
    env.pop("ID6_FAKE_MOST", None)
    env.pop("ID6_FAKE_MOST_DELAY_MS", None)
    if fake:
        env["ID6_FAKE_MOST"] = fake
    return env


class MgFlasherHsfzTest(unittest.TestCase):
    """test_drive_apps.py: the worker on a simulated HSFZ gateway."""

    def run_worker(self, args, transactions):
        errors = []
        with socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            listener.settimeout(3)

            def gateway():
                try:
                    with ExitStack() as connections:
                        conn = connections.enter_context(listener.accept()[0])
                        conn.settimeout(3)
                        for request, responses in transactions:
                            size, control = struct.unpack(">IH", exact(conn, 6))
                            self.assertEqual(control, 1)
                            self.assertEqual(exact(conn, size), bytes.fromhex("f412" + request))
                            for response in responses:
                                conn.sendall(frame(1, bytes.fromhex("12f4" + response)))
                        self.assertEqual(conn.recv(1), b"", "Unexpected repeat or extra command")
                except Exception as error:
                    errors.append(error)

            thread = threading.Thread(target=gateway)
            thread.start()
            result = subprocess.run(
                [WORKER, "--mg", "--host", "127.0.0.1", *args, "--port", str(listener.getsockname()[1])],
                capture_output=True, text=True, check=True, timeout=6, env=environment())
            thread.join(4)
            self.assertFalse(thread.is_alive())
            if errors:
                raise errors[0]
            self.assertNotIn("FAKE-MOST bind", result.stderr)
            return result.stdout

    def test_mgflasher_requires_supported_profile_and_gen2_radiator(self):
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory) / "mg.txt"
            base = [WORKER, "--mg", "--host", "127.0.0.1", "--profile", str(profile)]
            for contents in ("MGF2 2 LE\n", "MGF73 GEN1\nextra\n", "MGF73 GEN2\n\0"):
                profile.write_text(contents)
                result = subprocess.run([*base, "--map", "2"], capture_output=True, text=True, check=True,
                                        env=environment())
                self.assertIn("Select the DME generation", result.stdout)
            profile.write_text("MGF73 GEN1\n")
            result = subprocess.run([*base, "--radiator", "2"], capture_output=True, text=True, check=True,
                                    env=environment())
            self.assertIn("Gen 2 only", result.stdout)

    def test_mgflasher_verifies_gen2_antilag(self):
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory) / "mg.txt"
            profile.write_text("MGF73 GEN2\n")
            args = ["--profile", str(profile), "--antilag", "30"]
            result = self.run_worker(args, [
                ("231460107f1a02", ["63b80b"]),
                ("2e69481ecf", ["7f2e69"]),
                ("231460107f1402", ["634869"]),
                ("231460107f1a02", ["637017"]),
            ])
            self.assertEqual(result, "Verified: Antilag RPM: 3000 RPM\n")

    def test_gen2_controls_require_matching_did_and_readback(self):
        cases = [
            ("--cooling", "1", "231460107f9801", "2e694701b1", "634769", "6301", "Max Cooling: On"),
            ("--exhaust", "2", "231460107f6f01", "2e694902b4", "634969", "6302", "Exhaust flap: Open"),
            ("--valet", "1", "231460107fc701", "2e694a01b4", "634a69", "6301", "Valet mode: On"),
            ("--ethanol-enable", "1", "231460107f8b01", "2e694b01b5", "634b69", "6301", "Ethanol override: On"),
            ("--radiator", "2", "2314b000734501", "2e694e02b9", "634e69", "6302", "Radiator flap: Open"),
        ]
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory) / "mg.txt"
            profile.write_text("MGF73 GEN2\n")
            for mode, value, current, command, echoed, result, label in cases:
                with self.subTest(mode=mode):
                    args = ["--profile", str(profile), mode, value]
                    self.assertEqual(self.run_worker(args, [
                        (current, ["6300"]), (command, ["7f2e69"]),
                        ("231460107f1402", [echoed]), (current, [result]),
                    ]), f"Verified: {label}\n")

    def test_failed_write_is_not_replayed(self):
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory) / "mg.txt"
            profile.write_text("MGF73 GEN2\n")
            args = ["--profile", str(profile), "--cooling", "1"]
            for reply, message in (("7f2e21", "refused"), ("7f2e31", "refused"),
                                   ("7f2e78", "Timed out. Result unknown.")):
                with self.subTest(reply=reply):
                    self.assertIn(message, self.run_worker(args, [
                        ("231460107f9801", ["6300"]), ("2e694701b1", [reply]),
                    ]))

    def test_refresh_stops_after_read_timeout(self):
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory) / "mg.txt"
            profile.write_text("MGF73 GEN1\n")
            args = ["--profile", str(profile), "--status", "0"]
            result = self.run_worker(args, [("23145180f60602", ["7f2378"])])
            self.assertIn("timed out", result)

    def test_mgflasher_gen1_ethanol_readback_and_mismatch(self):
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory) / "mg.txt"
            profile.write_text("MGF73 GEN1\n")
            args = ["--profile", str(profile), "--ethanol-value", "60"]
            current = "23145180f5fc02"
            prefix = [(current, ["631388"]), ("2e694c3cf1", ["7f2e69"])]
            self.assertEqual(self.run_worker(args, prefix + [
                ("23145180f5d402", ["63694c"]), (current, ["632ee0"]),
            ]), "Verified: Ethanol override value: 60.00%\n")
            self.assertIn("checksum", self.run_worker(args, prefix + [
                ("23145180f5d402", ["639696"]),
            ]))
            self.assertIn("did not verify", self.run_worker(args, prefix + [
                ("23145180f5d402", ["63694c"]), (current, ["631388"]),
            ]))
            self.assertIn("No command sent", self.run_worker(args, [
                (current, ["7f2331"]),
            ]))

    def test_refresh_reads_every_setting_of_the_profile(self):
        # SupraLink's own case: Refresh on Gen 1 reads the twelve Gen 1 addresses in
        # the worker's order and leaves out the Gen 2 radiator flap.
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory) / "mg.txt"
            profile.write_text("MGF73 GEN1\n")
            reads = [("23145180f60602", ["630002"]), ("23145180f66a01", ["6302"]),
                     ("23145180f6a101", ["6300"]), ("23145180f5da02", ["631770"]),
                     ("23145180f67501", ["6302"]), ("23145180f6f501", ["6300"]),
                     ("23145180f69101", ["6301"]), ("23145180f5fc02", ["631388"]),
                     ("23145180f5fe02", ["63001e"]), ("23145180f5d802", ["63000c"]),
                     ("23145180f6f601", ["6300"]), ("23145180f66701", ["635a"])]
            result = self.run_worker(["--profile", str(profile), "--status", "0"], reads)
            self.assertEqual(result, "Map slot: 2\nBurbles: Level 1\nMax Cooling: Off\nAntilag RPM: 3000 RPM\n"
                                     "Exhaust flap: Open\nValet mode: Off\nEthanol override: On\n"
                                     "Ethanol override value: 25.00%\nEthanol content: 30%\nAntilag counter: 12\n"
                                     "Valet limits exceeded: 0\nConfirmation byte: 0x5A\n")


class MgFlasherTransportTest(unittest.TestCase):
    def test_unverified_slots_never_open_enet_or_most(self):
        with tempfile.TemporaryDirectory() as directory, socket.socket() as listener:
            profile = Path(directory) / "mg.txt"
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            listener.setblocking(False)
            for generation in (1, 2):
                profile.write_text(f"MGF73 GEN{generation}\n")
                for mode, count in (("--map", 5), ("--burbles", 6)):
                    for slot in range(count):
                        result = subprocess.run(
                            [WORKER, "--mg", "--host", "127.0.0.1", "--profile", str(profile),
                             mode, str(slot), "--port", str(listener.getsockname()[1])],
                            capture_output=True, text=True, env=environment("tuning"), timeout=6, check=True)
                        self.assertEqual(result.stdout, "Slot validity unavailable. No command sent.\n",
                                         (generation, mode, slot))
                        self.assertNotIn("FAKE-MOST", result.stderr)
                        with self.assertRaises(BlockingIOError):
                            listener.accept()

    def test_most_verifies_cooling_and_stops_on_lost_read(self):
        with tempfile.TemporaryDirectory() as directory, socket.socket() as sock:
            profile = Path(directory) / "mg.txt"
            profile.write_text("MGF73 GEN2\n")
            sock.bind(("127.0.0.1", 0))
            for mode, value, fake, expected, counts in (
                ("--cooling", "1", "tuning", "Verified: Max Cooling: On", "requests=4 writes=1"),
                ("--cooling", "1", "up", "No command sent.", "requests=1 writes=0"),
                ("--status", "0", "tuning", "Map slot: 2\nBurbles: unavailable", "requests=13 writes=0"),
                ("--status", "0", "tuning-silent", "Refresh timed out.", "requests=1 writes=0"),
            ):
                r = subprocess.run([WORKER, "--mg", "--host", "127.0.0.1", "--profile", str(profile),
                                    mode, value, "--port", str(sock.getsockname()[1])],
                                   capture_output=True, text=True, env=environment(fake), timeout=15, check=True)
                self.assertTrue(r.stdout.startswith("MOST\n"), r.stdout)
                self.assertIn(expected, r.stdout)
                self.assertIn(counts, r.stderr)


class CollectorArgumentsTest(unittest.TestCase):
    """SupraLink's own entry: the plugin passes the profile, the mode and the value."""

    def test_plugin_form_and_bad_arguments(self):
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory) / "mg.txt"
            (Path(directory) / "tuning-suite").write_bytes(struct.pack("<I", 3))
            host = ["--mg", "--host", "127.0.0.1", "--profile", str(profile)]
            for args in (["--mg"], ["--mg", "--profile", str(profile), "--map"],
                         ["--mg", "--map", "2", "--transport", "most"],
                         host + ["--map", "5"], host + ["--burbles", "6"], host + ["--status", "1"],
                         host + ["--pump", "1"],
                         host + ["--antilag", "14"], host + ["--ethanol-value", "101"]):
                with self.subTest(args=args):
                    r = subprocess.run([WORKER, *args], capture_output=True, text=True, cwd=directory, env=environment(), timeout=15)
                    self.assertEqual((r.returncode, r.stdout), (2, ""))
            # The plugin form without a profile: the worker asks for one first.
            plugin = [WORKER, "--mg", "--profile", str(profile), "--map", "2"]
            r = subprocess.run(plugin, capture_output=True, text=True, cwd=directory, env=environment(), timeout=15)
            self.assertEqual((r.returncode, r.stdout),
                             (0, "Select the DME generation for MG Custom Code 7.3–7.3.4 first.\n"))
            # Neither the active-tile shortcut nor any menu choice can fall back to MOST.
            profile.write_text("MGF73 GEN2\n")
            for mode, value in (("--map", "0"), ("--map", "2"), ("--burbles", "5")):
                r = subprocess.run([*plugin[:-2], mode, value], capture_output=True, text=True,
                                   cwd=directory, env=environment("tuning"), timeout=6, check=True)
                self.assertEqual(r.stdout, "Slot validity unavailable. No command sent.\n")
                self.assertNotIn("FAKE-MOST", r.stderr)
            plugin[-2:] = ["--status", "0"]
            r = subprocess.run(plugin, capture_output=True, text=True, cwd=directory, env=environment(), timeout=15)
            self.assertEqual((r.returncode, r.stdout), (0, GATEWAY))


if __name__ == "__main__":
    WORKER = str(Path(sys.argv.pop(1)).resolve())
    unittest.main(verbosity=1)
