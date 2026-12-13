"""Run the collector's one-shot --bm3 mode with iDriveDeck's Bootmod3 worker tests.

The cases and their byte sequences are copied from iDriveDeck
(source/native/tests/test_drive_apps.py and test_oneshot_most.py at 9c947a5,
MIT License, ID6 Apps contributors). They show that the port sends exactly the
requests of the original worker and prints the same messages. The HSFZ cases
answer from a simulated gateway on the host; the MOST cases use the fake DME
of tests/fake_most_env.c after a refused gateway connect.

Usage: python3 test_bm3_worker.py <host-worker>
"""
from contextlib import ExitStack
import os
import socket
import struct
import subprocess
import sys
import threading
import unittest

WORKER = None
BM3_CLEAR = ("2c03f301", ["6c03f301"])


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


class Bootmod3HsfzTest(unittest.TestCase):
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
                            if conn is None:
                                conn = connections.enter_context(listener.accept()[0])
                                conn.settimeout(3)
                            size, control = struct.unpack(">IH", exact(conn, 6))
                            self.assertEqual(control, 1)
                            self.assertEqual(exact(conn, size), bytes.fromhex("f412" + request))
                            if responses is None:
                                conn.close()
                                conn = None
                                continue
                            for response in responses:
                                conn.sendall(frame(1, bytes.fromhex("12f4" + response)))
                        if conn is not None:
                            if transactions and not transactions[-1][1]:
                                conn.shutdown(socket.SHUT_WR)
                            self.assertEqual(conn.recv(1), b"", "Unexpected repeat or extra command")
                except Exception as error:
                    errors.append(error)

            thread = threading.Thread(target=gateway)
            thread.start()
            result = subprocess.run(
                [WORKER, "--bm3", "--host", "127.0.0.1", *args, "--port", str(listener.getsockname()[1])],
                capture_output=True, text=True, check=True, timeout=6, env=environment())
            thread.join(4)
            self.assertFalse(thread.is_alive())
            if errors:
                raise errors[0]
            return result.stdout

    def test_bm3_current_map_uses_direct_read_when_dynamic_did_is_unsupported(self):
        marker = bytearray(255)
        marker[:4] = b"BM3_"
        tag = b"~|~___#F4C9L8G05ABCDE\x00"
        marker[84:84 + len(tag)] = tag
        result = self.run_worker(["--current-map", "0"], [
            BM3_CLEAR,
            ("2c02f30124807ffe5000ff", ["7f2c31"]),
            ("2314807ffe50ff", ["63" + marker.hex()]),
            ("23145003800601", ["6302"]),
        ])
        self.assertEqual(result, "Current map: 3\n")

    def test_bm3_reads_actual_map_after_write_acceptance_or_refusal(self):
        marker = b"BM3_R #011000".ljust(255, b"\x00")
        identify = [BM3_CLEAR, ("2c02f30124807ffe5000ff", ["6c02f301"]), ("22f301", ["62f301" + marker.hex()])]
        for write_reply, map_byte, expected in (
            ("7d", "01", "Map 2 verified by DME readback.\n"),
            ("7d", "00", "Map 2 change unconfirmed. Current map: 1.\n"),
            ("7f3d31", "00", "Map 2 change unconfirmed. Current map: 1.\n"),
        ):
            with self.subTest(write_reply=write_reply, map_byte=map_byte):
                result = self.run_worker(["--map", "2"], identify + [
                    ("3d14d001d006020101", [write_reply]), ("2314d001d00601", ["63" + map_byte])
                ])
                self.assertEqual(result, expected)

    def test_bm3_security_refusal_stops_identification(self):
        result = self.run_worker(["--current-map", "0"], [
            BM3_CLEAR,
            ("2c02f30124807ffe5000ff", ["7f2c33"]),
        ])
        self.assertIn("identification refused (NRC 33)", result)

    def test_bm3_s58_binary_marker_and_invalid_slot(self):
        marker = bytearray(255)
        marker[:4] = b"BM3_"
        tag = b"#F4C9L8R02GGGJM_G87_RWD_USA_\x00"
        marker[101:101 + len(tag)] = tag
        result = self.run_worker(["--current-map", "0"], [
            BM3_CLEAR,
            ("2c02f30124807ffe5000ff", ["6c02f301"]),
            ("22f301", ["62f301" + marker.hex()]),
            ("23146003800601", ["6304"]),
        ])
        self.assertEqual(result, "Current map unavailable.\n")

    def test_bm3_clears_accumulated_marker_before_trying_the_next_location(self):
        marker = b"BM3_R #011000".ljust(255, b"\x00")
        result = self.run_worker(["--current-map", "0"], [
            BM3_CLEAR, ("2c02f30124807ffe5000ff", ["6c02f301"]),
            ("22f301", ["62f301" + b"BM3_R #UNKNOWN".ljust(255, b"\x00").hex()]),
            BM3_CLEAR, ("2c02f301240977fe4c00ff", ["6c02f301"]),
            ("22f301", ["62f301" + marker.hex()]),
            ("2314d001d00601", ["6301"]),
        ])
        self.assertEqual(result, "Current map: 2\n")

    def test_bm3_fixed_commands_skip_marker_discovery(self):
        for mode, value, request, reply in (
            ("--sound", "1", "2e5ffd00", "6e5ffd"),
            ("--flap", "2", "2f60fd032328", "6f60fd03"),
        ):
            result = self.run_worker([mode, value], [(request, [reply])])
            self.assertIn("accepted by DME", result)

    def test_s55_flap_uses_worker_specific_retry_after_explicit_rejection(self):
        for value, short, retry in (("1", "2f60fd0314fe", "2f60fd03147afaff"),
                                    ("2", "2f60fd032328", "2f60fd03eb85faff")):
            for nrc in ("13", "31"):
                with self.subTest(value=value, nrc=nrc):
                    result = self.run_worker(["--flap", value], [
                        (short, ["7f2f" + nrc]), (retry, ["6f60fd03"]),
                    ])
                    self.assertRegex(result, r"accepted by DME")

    def test_flap_rejection_for_conditions_or_missing_reply_is_never_retried(self):
        for replies in (["7f2f22"], []):
            with self.subTest(replies=replies):
                self.run_worker(["--flap", "1"], [("2f60fd0314fe", replies)])

    def test_bm3_burble_preset_uses_automatically_identified_rom(self):
        marker = b"BM3_R #011000".ljust(255, b"\x00")
        timing = "f0" * 24
        result = self.run_worker(["--burbles", "2"], [
            BM3_CLEAR,
            ("2c02f30124807ffe5000ff", ["7f2c7e"]),
            ("2314807ffe50ff", ["63" + marker.hex()]),
            ("3d14d001d11618" + timing, ["7d"]),
            ("3d14d001d0990101", ["7d"]),
            ("2314d001d11618", ["63" + timing]),
            ("2314d001d09901", ["6301"]),
        ])
        self.assertEqual(result, "Burble preset 8 verified by DME readback.\n")


class Bootmod3MostTest(unittest.TestCase):
    """test_oneshot_most.py: the MOST fallback after a refused gateway connect."""

    def disconnected(self, args, fake="up"):
        # Reserve a local TCP port without listening so connect fails predictably.
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = str(sock.getsockname()[1])
            return subprocess.run([WORKER, "--bm3", "--host", "127.0.0.1", *args, "--port", port],
                                  capture_output=True, text=True, env=environment(fake), timeout=15)

    def test_bootmod3_fallback_short_commands(self):
        for args, message in [
            (["--map", "2"], "Map 2 verified by DME readback."),
            (["--sound", "1"], "Active Sound request accepted by DME."),
            (["--flap", "1"], "Exhaust flap request accepted by DME."),
        ]:
            with self.subTest(args=args):
                r = self.disconnected(args)
                self.assertEqual(r.returncode, 0)
                self.assertIn("transport: MOST", r.stderr)
                self.assertEqual(r.stdout.strip(), message)

    def test_bootmod3_blocks_unknown_rom(self):
        r = self.disconnected(["--map", "2"], "bm3-unknown")
        self.assertEqual(r.stdout.strip(), "This Bootmod3 CustomROM is outside the supported profile list.")

    def test_bootmod3_burbles_requires_hsfz(self):
        r = self.disconnected(["--burbles", "2"])
        self.assertEqual(r.stdout.strip(), "Burble presets require the HSFZ gateway.")
        self.assertNotIn("FAKE-MOST bind", r.stderr)


class CollectorArgumentsTest(unittest.TestCase):
    """SupraLink's own entry: the plugin passes only the mode and value."""

    def test_plugin_form_and_bad_arguments(self):
        for args in (["--bm3"], ["--bm3", "--map"], ["--bm3", "--map", "2", "--transport", "most"],
                     ["--bm3", "--host", "127.0.0.1", "--map", "5"], ["--bm3", "--host", "127.0.0.1", "--pump", "1"]):
            with self.subTest(args=args):
                r = subprocess.run([WORKER, *args], capture_output=True, text=True, env=environment(), timeout=15)
                self.assertEqual((r.returncode, r.stdout), (2, ""))
        # The plugin form: no gateway listens at the host build's address and no
        # MOST library loads, so the worker reports the gateway as unavailable.
        r = subprocess.run([WORKER, "--bm3", "--current-map", "0"], capture_output=True, text=True,
                           env=environment(), timeout=15)
        self.assertEqual((r.returncode, r.stdout), (0, "Diagnostic gateway unavailable.\n"))


if __name__ == "__main__":
    WORKER = sys.argv.pop(1)
    unittest.main(verbosity=1)
