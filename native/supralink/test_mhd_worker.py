"""Run the collector's one-shot --mhd-maps and --exhaust-flap modes with iDriveDeck's tests.

The cases and their byte sequences are copied from iDriveDeck
(source/native/tests/test_drive_apps.py and test_oneshot_most.py at 9c947a5,
MIT License, ID6 Apps contributors). They show that the ports of
mhd_maps_worker.c and exhaust_flap_worker.c send exactly the requests of the
originals, print the same messages and keep their transport. The HSFZ cases
answer from a simulated gateway on the host; the MOST cases use the fake DME
of tests/fake_most_env.c. The Max Cooling cases and the collector's own entry
at the end are SupraLink's.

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
            return getattr(result, stream)

    def test_map_two_has_only_one_request_and_requires_matching_echo(self):
        result = self.run_worker("--mhd-maps", ["--map", "2"],
                                 [("2f0101", ["7f2f78", "6f0100", "6f0101"])])
        self.assertEqual(result, "Accepted by DME: Map 2\n")

    def test_wrong_echo_does_not_confirm_and_refusal_is_reported(self):
        result = self.run_worker("--mhd-maps", ["--map", "1"], [("2f0100", ["6f0101"])])
        self.assertIn("Map result unknown", result)
        result = self.run_worker("--mhd-maps", ["--map", "1"], [("2f0100", ["7f2f31"])])
        self.assertIn("refused by DME (NRC 31)", result)

    def test_maps_three_and_four_use_their_own_slot_bytes(self):
        for slot, index in ((1, "00"), (3, "02"), (4, "03")):
            with self.subTest(slot=slot):
                result = self.run_worker("--mhd-maps", ["--map", str(slot)],
                                         [("2f01" + index, ["6f01" + index])])
                self.assertEqual(result, f"Accepted by DME: Map {slot}\n")

    def test_s55_flap_uses_worker_specific_retry_after_explicit_rejection(self):
        for value, short, retry in (("1", "2f60fd0314fe", "2f60fd0319990aff"),
                                    ("2", "2f60fd032328", "2f60fd03e6660aff")):
            with self.subTest(value=value):
                result = self.run_worker("--exhaust-flap", ["--flap", value], [
                    (short, ["7f2f13"]), (retry, ["6f60fd03"]),
                ])
                self.assertRegex(result, r"Confirmed:")

    def test_flap_rejection_for_conditions_or_missing_reply_is_never_retried(self):
        for replies in (["7f2f22"], []):
            with self.subTest(replies=replies):
                self.run_worker("--exhaust-flap", ["--flap", "1"], [("2f60fd0314fe", replies)])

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
        result = self.run_worker("--mhd-maps", ["--cooling", "0"], [("2f0300", ["7f2f22"])])
        self.assertEqual(result, "Max Cooling off refused by DME (NRC 22)\n")


class MhdMostTest(unittest.TestCase):
    """test_oneshot_most.py: the MOST route of the same workers."""

    def disconnected(self, mode, args, fake="up"):
        # Reserve a local TCP port without listening so connect fails predictably.
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = str(sock.getsockname()[1])
            return run(mode, ["--host", "127.0.0.1", *args, "--port", port], fake)

    def test_integrated_exhaust_fallback(self):
        for mode, label in enumerate(("auto", "open", "closed")):
            with self.subTest(mode=mode):
                r = self.disconnected("--exhaust-flap", ["--flap", str(mode)])
                self.assertEqual(r.returncode, 0)
                self.assertIn("transport: MOST", r.stderr)
                self.assertEqual(r.stdout.strip(), f"Confirmed: Exhaust {label}")

    def test_integrated_exhaust_reports_refusal(self):
        r = self.disconnected("--exhaust-flap", ["--flap", "1"], "mhd-refuse")
        self.assertEqual(r.stdout.strip(), "Exhaust open refused by DME (NRC 31)")

    def test_mhd_most_confirmed(self):
        r = run("--mhd-maps", ["--host", "127.0.0.1", "--transport", "most", "--map", "2"], "up")
        self.assertEqual(r.stdout, "Accepted by DME: Map 2\n")
        self.assertEqual(r.returncode, 0)
        self.assertIn("transport: MOST", r.stderr)

    def test_mhd_most_refused(self):
        r = run("--mhd-maps", ["--host", "127.0.0.1", "--transport", "most", "--map", "2"], "mhd-refuse")
        self.assertEqual(r.stdout, "Map 2 refused by DME (NRC 31)\n")

    def test_mhd_most_unknown(self):
        r = run("--mhd-maps", ["--host", "127.0.0.1", "--transport", "most", "--map", "2"], "no-server")
        self.assertEqual(r.stdout, "Diagnostic gateway unavailable\n")

    def test_mhd_falls_back_after_one_refused_connect(self):
        r = self.disconnected("--mhd-maps", ["--map", "3"])
        self.assertEqual(r.stdout, "Accepted by DME: Map 3\n")
        self.assertIn("transport: MOST", r.stderr)

    def test_mhd_waits_for_busy_lease(self):
        thread = hold_lease(2.4)
        try:
            r = run("--mhd-maps", ["--host", "127.0.0.1", "--transport", "most", "--map", "2"], "up")
        finally:
            thread.join()
        self.assertEqual(r.stdout, "Accepted by DME: Map 2\n")

    def test_mhd_result_before_close(self):
        """With a slow DME the close takes a second; the result must reach the pipe's end before it."""
        proc = subprocess.Popen([WORKER, "--mhd-maps", "--host", "127.0.0.1", "--transport", "most", "--map", "2"],
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                env=environment("up", 1000))
        try:
            out = proc.stdout.read()
            at_eof = time.monotonic()
            self.assertEqual(proc.wait(10), 0)
            exited = time.monotonic()
        finally:
            if proc.poll() is None:
                proc.kill()
            err = proc.communicate()[1]
        self.assertEqual(out, "Accepted by DME: Map 2\n")
        self.assertGreater(exited - at_eof, 0.5)
        self.assertIn("FAKE-MOST exit unregister_target=1 unregister_client=1 free=1", err)

    def test_mhd_busy_after_3s(self):
        thread = hold_lease(4.5)
        try:
            start = time.monotonic()
            r = run("--mhd-maps", ["--host", "127.0.0.1", "--transport", "most", "--map", "2"], "up")
            waited = time.monotonic() - start
        finally:
            thread.join()
        self.assertEqual(r.stdout, BUSY)
        self.assertGreaterEqual(waited, 2.8)
        self.assertLess(waited, 4.5)

    # SupraLink's: Max Cooling over MOST with the fake DME's 1726 RPM.
    def test_max_cooling_over_most(self):
        for value, state in (("1", "on"), ("0", "off")):
            with self.subTest(value=value):
                r = self.disconnected("--mhd-maps", ["--cooling", value])
                self.assertEqual(r.stdout, f"Accepted by DME: Max Cooling {state}\n")


class CollectorArgumentsTest(unittest.TestCase):
    """SupraLink's own entry: the plugin passes only the worker's option and value."""

    def test_plugin_form_and_bad_arguments(self):
        for args in (["--mhd-maps"], ["--mhd-maps", "--map", "5"], ["--exhaust-flap", "--flap", "3"],
                     ["--mhd-maps", "--pump", "1"], ["--mhd"], ["--mhd", "1"],
                     ["--exhaust-flap", "--host", "127.0.0.1"]):
            with self.subTest(args=args):
                r = subprocess.run([WORKER, *args], capture_output=True, text=True, env=environment(), timeout=15)
                self.assertEqual((r.returncode, r.stdout), (2, ""))
        # The plugin form adds the gateway and port of the telemetry. No gateway
        # listens at the host build's address, so the worker falls back to MOST;
        # without the MOST library it reports the gateway as unavailable.
        for mode, args, fake, want in (
            ("--mhd-maps", ["--map", "4"], "up", "Accepted by DME: Map 4\n"),
            ("--exhaust-flap", ["--flap", "2"], "up", "Confirmed: Exhaust closed\n"),
            ("--mhd-maps", ["--map", "1"], None, "Diagnostic gateway unavailable\n"),
        ):
            with self.subTest(mode=mode, fake=fake):
                r = run(mode, args, fake)
                self.assertEqual((r.returncode, r.stdout), (0, want))
                if fake:
                    self.assertIn("transport: MOST", r.stderr)


if __name__ == "__main__":
    WORKER = sys.argv.pop(1)
    unittest.main(verbosity=1)
