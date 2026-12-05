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
from test_replay import FRAME, OIL_GROUP, OVERVIEW_GROUP


# Change these signals on every read so repeated snapshots cannot hide old data.
SIGNALS = {
    "boost": (0, "224205"), "rpm": (1, "224807"), "pedal": (2, "225545"),
    "oil": (18, "224436"), "manifold": (24, "224a2d"),
    **{f"ign{i}": (25 + i, req) for i, req in enumerate(
        ("224a49", "224a4a", "224a4c", "224a4d", "224a4e", "224a4f",
         "225624", "2259fa", "2259fd"))},
}


class PacedECU(socketserver.StreamRequestHandler):
    def reply_delay(self, pid, did_count):
        return self.server.delay * (did_count if getattr(self.server, "per_did", False) else 1)

    def handle(self):
        counters = {}
        changing = {req for _, req in SIGNALS.values()}

        def reading(addr, single):
            reply = bytearray(payload(addr, single, 0))
            if single in changing:
                counters[single] = (counters.get(single, 0) + 1) % 120
                reply[-1] = counters[single]
            return reply

        def grouped_reading(addr, single):
            if single == getattr(self.server, "group_unavailable", None):
                return bytes.fromhex(single[2:] + "ffff")
            return reading(addr, single)[1:]

        while header := self.rfile.read(6):
            size, _ = struct.unpack(">IH", header)
            req = self.rfile.read(size)
            addr, pid = req[1], req[2:].hex()
            if getattr(self.server, "disconnect_after", None) == pid:
                self.server.disconnect_after = None
                return
            did_count = 1
            if addr == 0x12 and pid in (OVERVIEW_GROUP, OIL_GROUP):
                did_count = (len(pid) - 2) // 4
                if self.server.single_only:
                    reply = bytes.fromhex("7f2231")
                else:
                    reply = b"\x62" + b"".join(grouped_reading(addr, "22" + pid[i:i+4])
                                                for i in range(2, len(pid), 4))
            elif addr == 0x12 and pid == getattr(self.server, "single_nrc", None):
                reply = bytes.fromhex("7f2231")
            else:
                reply = reading(addr, pid)
            time.sleep(self.reply_delay(pid, did_count))
            body = bytes((addr, req[0])) + reply
            self.wfile.write(struct.pack(">IH", len(body), 1) + body)


def measure(child, page, names, seconds=4):
    child.stdin.write(bytes([page]))
    start = time.monotonic()
    last_value, last_change = {}, {}
    gaps = {name: [] for name in names}
    acknowledged = False
    while time.monotonic() - start < seconds:
        if not select.select([child.stdout], [], [], 2)[0]:
            raise AssertionError("collector stopped publishing")
        packet = child.stdout.read(FRAME.size)
        _, valid, *values = FRAME.unpack(packet)
        if struct.unpack_from("<I", packet, 20)[0] != page:
            continue
        acknowledged = True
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


class GroupCostECU(PacedECU):
    def reply_delay(self, pid, did_count):
        self.server.requests.append(pid)
        if pid in self.server.slow_once:
            self.server.slow_once.remove(pid)
            return 0.100
        if did_count>1 and self.server.group_delay is not None:
            return self.server.group_delay
        return super().reply_delay(pid, did_count)


def check_group_costs(collector, server):
    pages = ((0, OVERVIEW_GROUP, ("boost", "rpm", "oil")), (1, OIL_GROUP, ("rpm", "oil")),
             (5, OIL_GROUP, ("rpm", "oil")))
    for mode, delay in (("per DID", .022), ("single outlier", .005), ("flat 45 ms", .045),
                        ("partial group savings", .028)):
        server.per_did = mode == "per DID"
        server.delay = delay
        server.group_delay = .047 if mode == "partial group savings" else None
        server.slow_once = {group for _, group, _ in pages} if mode == "single outlier" else set()
        server.requests = []
        with subprocess.Popen([collector], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as child:
            try:
                for page, group, names in pages:
                    start = len(server.requests)
                    gaps, acknowledged = measure(child, page, names, seconds=2.5)
                    requests = server.requests[start:]
                    assert acknowledged and group in requests, f"page {page} never tried its group"
                    if server.per_did:
                        last_group = len(requests) - 1 - requests[::-1].index(group)
                        singles = requests[last_group + 1:]
                        for name in names:
                            assert SIGNALS[name][1] in singles, (
                                f"page {page} kept the costly group instead of reading {name} individually")
                        # The fast values must keep changing on the pipe after the handover.
                        start = len(server.requests)
                        measure(child, page, names, seconds=2)
                        individual = server.requests[start:]
                        assert group not in individual, f"page {page} retried the costly group"
                        if page == 0:
                            for name in ("boost", "rpm"):
                                indices = [i for i, pid in enumerate(individual) if pid == SIGNALS[name][1]]
                                gaps = [b - a for a, b in zip(indices, indices[1:])]
                                assert gaps and max(gaps) <= 3, f"{name} delayed for {max(gaps, default=0)} reads"
                        if page == 5:
                            # A new transport may complete the same group efficiently.
                            server.per_did = False
                            server.delay = .010
                            start = len(server.requests)
                            server.disconnect_after = SIGNALS["rpm"][1]
                            measure(child, page, names, seconds=2.5)
                            assert server.requests[start:].count(group) >= 4, "group cost survived reconnect"
                    else:
                        fast = {SIGNALS[name][1] for name in names} | {group}
                        last_fast = next(req for req in reversed(requests) if req in fast)
                        assert group not in server.slow_once and requests.count(group) >= 4 and last_fast == group, (
                            f"page {page} stopped grouping on {mode} replies")
                        if mode == "partial group savings" and page == 5:
                            print(f"G-meter at 28 ms per single / 47 ms per group: p95 gaps {gaps}", flush=True)
            finally:
                child.terminate()
    print("PASS: Overview, Oil and G-meter adapt to sustained group costs and keep useful groups")


def check_group_with_single_nrc(collector, server):
    server.single_only = False
    server.per_did = False
    server.delay = .028
    server.group_delay = .120
    server.slow_once = set()
    server.single_nrc = SIGNALS["oil"][1]
    for group_only in (False, True):
        server.group_unavailable = None if group_only else server.single_nrc
        server.requests = []
        names = ("rpm", "oil") if group_only else ("rpm",)
        with subprocess.Popen([collector], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as child:
            try:
                _, acknowledged = measure(child, 5, names, seconds=2)
                assert acknowledged and OIL_GROUP in server.requests
                fast = {OIL_GROUP, SIGNALS["rpm"][1], SIGNALS["oil"][1]}
                last_fast = next(req for req in reversed(server.requests) if req in fast)
                if group_only:
                    assert last_fast == OIL_GROUP, "timing fallback lost oil only available in grouped replies"
                else:
                    assert last_fast != OIL_GROUP, "an individual NRC prevented timing an otherwise costly group"
            finally:
                child.terminate()
    print("PASS: completed refusals count toward polling cost, while groups preserve otherwise unavailable values")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("collector", type=Path)
    parser.add_argument("--report-only", action="store_true")
    parser.add_argument("--single-only", action="store_true",
                        help="simulate a DME that rejects grouped reads")
    parser.add_argument("--per-did", action="store_true",
                        help="apply the simulated delay to each DID in a grouped read")
    parser.add_argument("--check-group-costs", action="store_true",
                        help="check the response to sustained and one-off expensive grouped reads")
    parser.add_argument("--reply-ms", type=float, default=10,
                        help="simulated ECU reply delay in milliseconds (default 10)")
    args = parser.parse_args()
    if not math.isfinite(args.reply_ms) or args.reply_ms < 0:
        parser.error("--reply-ms must be a finite, nonnegative delay")
    class Server(socketserver.ThreadingTCPServer):
        allow_reuse_address = True
        daemon_threads = True
    with Server(("127.0.0.1", 46801), GroupCostECU if args.check_group_costs else PacedECU) as server:
        server.delay = args.reply_ms / 1000
        server.single_only = args.single_only
        server.per_did = args.per_did
        threading.Thread(target=server.serve_forever, daemon=True).start()
        if args.check_group_costs:
            check_group_costs(args.collector.resolve(), server)
            check_group_with_single_nrc(args.collector.resolve(), server)
            raise SystemExit
        with subprocess.Popen([args.collector.resolve()], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, bufsize=0) as child:
            failures = []
            try:
                # At 20 ms, three separate reads alone exceed a 50 ms budget.
                # Protect boost and shift-light RPM when the single-read link fills.
                separate_reads = args.single_only or args.per_did
                if separate_reads and args.reply_ms > 10:
                    overview = {"boost": 85, "rpm": 85, "oil": 350}
                else:
                    limit = 60 if separate_reads or args.reply_ms > 10 else 40
                    overview = dict.fromkeys(("boost", "rpm", "oil"), limit)
                oil_rpm_limit = 55 if separate_reads and args.reply_ms > 10 else 40
                for page, limits in ((0, overview),
                                     (1, {"rpm": oil_rpm_limit, "oil": 90}),
                                     (5, {"rpm": oil_rpm_limit, "oil": 90}),
                                     (3, {"manifold": 45}),
                                     (4, {f"ign{i}": 240 for i in range(9)})):
                    results, acknowledged = measure(child, page, limits)
                    print(f"page {page} p95 change intervals (ms): {results}", flush=True)
                    if not acknowledged:
                        failures.append(f"missing page {page} acknowledgement")
                    failures.extend((page, name, ms) for name, ms in results.items()
                                    if ms > limits[name])
            finally:
                child.terminate()
            assert args.report_only or not failures, f"slow signals: {failures}"
