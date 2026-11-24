"""Measure visible value changes at the real collector pipe with paced ECU replies."""
import argparse
import math
from pathlib import Path
import select
import socketserver
import struct
import subprocess
import threading
import time

from fixture import payload
from test_replay import FRAME


# Change these signals on every read so repeated snapshots cannot hide old data.
SIGNALS = {
    "boost": (0, "224205"), "rpm": (1, "224807"), "pedal": (2, "225545"),
    "oil": (18, "224436"), "manifold": (24, "224a2d"),
    **{f"ign{i}": (25 + i, req) for i, req in enumerate(
        ("224a49", "224a4a", "224a4c", "224a4d", "224a4e", "224a4f",
         "225624", "2259fa", "2259fd"))},
}


class PacedECU(socketserver.StreamRequestHandler):
    def handle(self):
        counters = {}
        changing = {req for _, req in SIGNALS.values()}
        while header := self.rfile.read(6):
            size, _ = struct.unpack(">IH", header)
            req = self.rfile.read(size)
            addr, pid = req[1], req[2:].hex()
            reply = bytearray(payload(addr, pid, 0))
            if pid in changing:
                counters[pid] = (counters.get(pid, 0) + 1) % 120
                reply[-1] = counters[pid]
            time.sleep(self.server.delay)
            body = bytes((addr, req[0])) + reply
            self.wfile.write(struct.pack(">IH", len(body), 1) + body)


def measure(child, page, names):
    child.stdin.write(bytes([page]))
    start = time.monotonic()
    last_value, last_change = {}, {}
    gaps = {name: [] for name in names}
    acknowledged = False
    while time.monotonic() - start < 4:
        if not select.select([child.stdout], [], [], 2)[0]:
            raise AssertionError("collector stopped publishing")
        packet = child.stdout.read(FRAME.size)
        _, valid, *values = FRAME.unpack(packet)
        acknowledged |= struct.unpack_from("<I", packet, 20)[0] == page
        now = time.monotonic()
        for name in names:
            index, _ = SIGNALS[name]
            if not valid & (1 << index) or last_value.get(name) == values[index]:
                continue
            if name in last_change and last_change[name] >= start + .6:
                gaps[name].append((now - last_change[name]) * 1000)
            last_value[name], last_change[name] = values[index], now
    for name, samples in gaps.items():
        assert len(samples) >= 3, f"page {page} starved {name}"
    return {name: round(sorted(g)[math.ceil(.95 * len(g)) - 1]) for name, g in gaps.items()}, acknowledged


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("collector", type=Path)
    parser.add_argument("--report-only", action="store_true")
    parser.add_argument("--reply-ms", type=float, default=10,
                        help="simulated ECU reply delay in milliseconds (default 10)")
    args = parser.parse_args()
    if not math.isfinite(args.reply_ms) or args.reply_ms < 0:
        parser.error("--reply-ms must be a finite, nonnegative delay")
    class Server(socketserver.ThreadingTCPServer):
        allow_reuse_address = True
        daemon_threads = True
    with Server(("127.0.0.1", 46801), PacedECU) as server:
        server.delay = args.reply_ms / 1000
        threading.Thread(target=server.serve_forever, daemon=True).start()
        with subprocess.Popen([args.collector.resolve()], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, bufsize=0) as child:
            failures = []
            try:
                for page, names, limit in ((0, ["boost", "rpm", "pedal"], 150),
                                           (1, ["rpm", "oil"], 150),
                                           (3, ["manifold"], 150),
                                           (4, [f"ign{i}" for i in range(9)], 240)):
                    results, acknowledged = measure(child, page, names)
                    print(f"page {page} p95 change intervals (ms): {results}", flush=True)
                    if not acknowledged:
                        failures.append(f"missing page {page} acknowledgement")
                    failures.extend(name for name, ms in results.items() if ms > limit)
            finally:
                child.terminate()
            assert args.report_only or not failures, f"slow signals: {failures}"
