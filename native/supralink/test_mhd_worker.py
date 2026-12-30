"""Run the collector's one-shot --mhd-maps and --exhaust-flap modes with iDriveDeck's tests.

Adapted from iDriveDeck (source/native/tests/test_drive_apps.py at 9c947a5,
MIT License, ID6 Apps contributors). All responses come from loopback fixtures.
Fake MOST covers connection fallback, refusal and lost replies.

Usage: python3 test_mhd_worker.py <host-worker>
"""
from contextlib import ExitStack
import os
import socket
import struct
import subprocess
import sys
import threading
import time
import tempfile
from pathlib import Path
import unittest

WORKER = None
BUSY = "Diagnostics busy. Wait a moment and try again.\n"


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


def environment(fake=None, delay_ms=None):
    env = dict(os.environ)
    env.pop("ID6_FAKE_MOST", None)
    env.pop("ID6_FAKE_MOST_DELAY_MS", None)
    if fake:
        env["ID6_FAKE_MOST"] = fake
    if delay_ms:
        env["ID6_FAKE_MOST_DELAY_MS"] = str(delay_ms)
    return env


def run(mode, args, fake=None, timeout=15, delay_ms=None):
    return subprocess.run([WORKER, mode, *args], capture_output=True, text=True,
                          env=environment(fake, delay_ms), timeout=timeout)


def hold_lease(seconds):
    """Hold 127.0.0.1:42861 for a while on a thread; returns once the lease is taken."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 42861))
    thread = threading.Thread(target=lambda: (time.sleep(seconds), sock.close()))
    thread.start()
    return thread


class MhdHsfzTest(unittest.TestCase):
    """test_drive_apps.py: the workers on a simulated HSFZ gateway."""

    def run_worker(self, mode, args, transactions, env=None, stream="stdout"):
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
                        if transactions and not transactions[-1][1]:
                            conn.shutdown(socket.SHUT_WR)
                        self.assertEqual(conn.recv(1), b"", "Unexpected repeat or extra command")
                except Exception as error:
                    errors.append(error)

            thread = threading.Thread(target=gateway)
            thread.start()
            result = subprocess.run(
                [WORKER, mode, "--host", "127.0.0.1", *args, "--port", str(listener.getsockname()[1])],
                capture_output=True, text=True, check=True, timeout=6, env=env or environment())
            thread.join(4)
            self.assertFalse(thread.is_alive())
            if errors:
                raise errors[0]
            self.assertNotIn("FAKE-MOST bind", result.stderr)
            return getattr(result, stream)

    def test_map_two_has_only_one_request_and_requires_matching_echo(self):
        result = self.run_worker("--mhd-maps", ["--map", "2"],
                                 [("2f0101", ["7f2f78", "6f0100", "6f0101"])])
        self.assertEqual(result, "Accepted by DME: Map 2\n")

    def test_wrong_echo_does_not_confirm_and_refusal_is_reported(self):
        result = self.run_worker("--mhd-maps", ["--map", "1"], [("2f0100", ["6f0101"])])
        self.assertIn("Timed out. Result unknown", result)
        result = self.run_worker("--mhd-maps", ["--map", "1"], [("2f0100", [])])
        self.assertIn("Map result unknown", result)
        result = self.run_worker("--mhd-maps", ["--map", "1"], [("2f0100", ["7f2f31"])])
        self.assertIn("refused by DME (NRC 31)", result)

    def test_maps_three_and_four_use_their_own_slot_bytes(self):
        for slot, index in ((1, "00"), (3, "02"), (4, "03")):
            with self.subTest(slot=slot):
                result = self.run_worker("--mhd-maps", ["--map", str(slot)],
                                         [("2f01" + index, ["6f01" + index])])
                self.assertEqual(result, f"Accepted by DME: Map {slot}\n")

    def test_flap_rejection_or_missing_reply_is_never_retried(self):
        for replies in (["7f2f22"], ["7f2f13"], []):
            with self.subTest(replies=replies):
                result = self.run_worker("--exhaust-flap", ["--flap", "1"], [("2f60fd0314fe", replies)])
                self.assertIn("refused" if replies else "unknown", result)

    def test_flap_requires_correct_control_echo(self):
        for reply in ("6f60fd00", "6f60fd"):
            result = self.run_worker("--exhaust-flap", ["--flap", "1"], [("2f60fd0314fe", [reply])])
            self.assertIn("Timed out", result)
        result = self.run_worker("--exhaust-flap", ["--flap", "1"], [("2f60fd0314fe", ["6f60fd03"])])
        self.assertEqual(result, "Confirmed: Exhaust open\n")

    def test_mhd_hsfz_never_binds(self):
        err = self.run_worker("--mhd-maps", ["--map", "2"], [("2f0101", ["6f0101"])],
                              env=environment("up"), stream="stderr")
        self.assertNotIn("FAKE-MOST bind", err)

    # SupraLink's: Max Cooling ON reads engine speed first, OFF does not.
    def test_max_cooling_on_needs_live_rpm_and_off_does_not(self):
        result = self.run_worker("--mhd-maps", ["--cooling", "1"],
                                 [("010c", ["410c1af8"]), ("2f0301", ["6f0301"])])
        self.assertEqual(result, "Accepted by DME: Max Cooling on\n")
        result = self.run_worker("--mhd-maps", ["--cooling", "1"], [("010c", ["410c07d0"])])
        self.assertEqual(result, "Start the engine first. Max Cooling ON needs live RPM.\n")
        for invalid in ("410cffff", "410c10", "7f0122"):
            result = self.run_worker("--mhd-maps", ["--cooling", "1"], [("010c", [invalid])])
            self.assertIn("live RPM", result)
        result = self.run_worker("--mhd-maps", ["--cooling", "0"], [("2f0300", ["7f2f22"])])
        self.assertEqual(result, "Max Cooling off refused by DME (NRC 22)\n")


class MhdTransportTest(unittest.TestCase):
    def test_auto_fallback_without_override(self):
        for mode, option in (("--mhd-maps", "--map"), ("--mhd-maps", "--cooling"),
                             ("--exhaust-flap", "--flap")):
            with self.subTest(mode=mode, option=option), socket.socket() as sock:
                sock.bind(("127.0.0.1", 0))
                args = ["--host", "127.0.0.1", option, "1", "--port", str(sock.getsockname()[1])]
                r = run(mode, args, "up" if option == "--map" else "tuning")
                expected = {"--map": "Accepted by DME: Map 1", "--cooling": "Accepted by DME: Max Cooling on",
                            "--flap": "Confirmed: Exhaust open"}[option]
                self.assertEqual((r.returncode, r.stdout), (0, f"MOST\n{expected}\n"))
                self.assertIn("writes=1", r.stderr)
                for transport in ("auto", "most"):
                    r = run(mode, args + ["--transport", transport], "up")
                    self.assertEqual(r.returncode, 2)
                    self.assertNotIn("FAKE-MOST bind", r.stderr)

    def test_most_refusal_and_timeout_are_final(self):
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            args = ["--host", "127.0.0.1", "--map", "2", "--port", str(sock.getsockname()[1])]
            for fake, result in (("mhd-refuse", "refused by DME"), ("tuning-silent", "Timed out")):
                r = run("--mhd-maps", args, fake)
                self.assertIn(result, r.stdout)
                self.assertEqual(r.stderr.count("FAKE-MOST bind"), 1)
                self.assertIn("requests=1 writes=1", r.stderr)

    def test_most_cooling_requires_a_live_engine(self):
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            args = ["--host", "127.0.0.1", "--cooling", "1", "--port", str(sock.getsockname()[1])]
            r = run("--mhd-maps", args, "tuning-silent")
            self.assertIn("needs live RPM", r.stdout)
            self.assertIn("requests=1 writes=0", r.stderr)

    def test_cancel_during_lease_wait_never_sends(self):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as lease, socket.socket() as gateway:
            lease.bind(("127.0.0.1", 42861))
            lease.settimeout(2)
            gateway.bind(("127.0.0.1", 0))
            gateway.listen()
            gateway.setblocking(False)
            with subprocess.Popen([WORKER, "--mhd-maps", "--host", "127.0.0.1", "--map", "2",
                                   "--port", str(gateway.getsockname()[1])],
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=environment("up")) as child:
                self.assertEqual(lease.recv(1), b"\1")
                child.terminate()
                _, err = child.communicate(timeout=1)
                self.assertNotIn(b"FAKE-MOST bind", err)
            with self.assertRaises(BlockingIOError):
                gateway.accept()

    def test_busy_lease_prevents_request(self):
        thread = hold_lease(2.5)
        try:
            r = run("--mhd-maps", ["--host", "127.0.0.1", "--map", "2"], "up")
        finally:
            thread.join()
        self.assertEqual(r.stdout, BUSY)


class CollectorArgumentsTest(unittest.TestCase):
    def test_plugin_form_and_bad_arguments(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "tuning-suite"
            path.write_bytes(struct.pack("<I", 1))
            for args in (["--mhd-maps"], ["--mhd-maps", "--map", "5"], ["--exhaust-flap", "--flap", "3"],
                         ["--mhd-maps", "--pump", "1"], ["--mhd"], ["--mhd", "1"],
                         ["--exhaust-flap", "--host", "127.0.0.1"]):
                with self.subTest(args=args):
                    r = subprocess.run([WORKER, *args], capture_output=True, text=True,
                                       cwd=folder, env=environment(), timeout=5)
                    self.assertEqual((r.returncode, r.stdout), (2, ""))

    def test_stock_stale_and_corrupt_preferences_never_contact_gateway(self):
        with tempfile.TemporaryDirectory() as folder, socket.socket() as sock:
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            sock.bind(("127.0.0.1", 46801))
            sock.listen()
            sock.setblocking(False)
            path = Path(folder) / "tuning-suite"
            for data in (None, b"\0"*4, b"\1", b"\1\0\0\0\0", struct.pack("<I", 2)):
                if data is not None:
                    path.write_bytes(data)
                r = subprocess.run([WORKER, "--mhd-maps", "--map", "2"], capture_output=True, text=True,
                                   cwd=folder, env=environment("up"), timeout=5)
                self.assertIn("Platform inactive", r.stdout)
                self.assertNotIn("FAKE-MOST bind", r.stderr)
                with self.assertRaises(BlockingIOError):
                    sock.accept()

    def test_tunnel_handoff_and_telemetry_recovery(self):
        from test_most_fallback import RPM, most_rpm, wait_for, worker

        with worker(WORKER, "up", ["--transport", "most"], delay_ms=30) as (frames, _), socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            args = ["--host", "127.0.0.1", "--map", "2", "--port", str(sock.getsockname()[1])]
            wait_for(frames, most_rpm, timeout=5)
            for mode, expected in (("up", "Accepted"), ("mhd-refuse", "refused")):
                result = run("--mhd-maps", args, mode)
                self.assertIn(expected, result.stdout)
                self.assertIn("requests=1 writes=1", result.stderr)
                # Require a fresh RPM exchange after the worker has exited.
                ended = int(time.monotonic() * 1000)
                wait_for(frames, lambda f: f[0] > ended and f[-3] & RPM and most_rpm(f), timeout=5)

    def test_tuning_handoff_and_telemetry_recovery(self):
        from test_most_fallback import (RPM, SwitchableGateway, full_hsfz, gateway, wait_for, worker)

        class TuningGateway(SwitchableGateway):
            def response(self, target, req, mode):
                if target == 0x12 and req == "2f0101":
                    with self.server.lock:
                        self.server.requests.append(len(self.server.clients))
                    return bytes.fromhex(self.server.answer)
                return super().response(target, req, mode)

        with tempfile.TemporaryDirectory() as folder, gateway(handler=TuningGateway) as server, \
                worker(WORKER, "up", ["--transport", "hsfz"]) as (frames, _):
            (Path(folder) / "tuning-suite").write_bytes(struct.pack("<I", 1))
            server.requests = []
            for answer, expected in (("6f0101", "Accepted"), ("7f2f31", "refused"), ("6f0100", "Timed out")):
                server.answer = answer
                before = wait_for(frames, full_hsfz, timeout=5)
                r = subprocess.run([WORKER, "--mhd-maps", "--map", "2"], cwd=folder,
                                   capture_output=True, text=True, env=environment("up"), timeout=6)
                self.assertIn(expected, r.stdout)
                self.assertNotIn("FAKE-MOST bind", r.stderr)
                wait_for(frames, lambda f: f[-2] > before[-2] and f[-3] & RPM and full_hsfz(f), timeout=3)
            self.assertEqual(server.requests, [1, 1, 1])


if __name__ == "__main__":
    WORKER = str(Path(sys.argv.pop(1)).resolve())
    unittest.main(verbosity=1)
