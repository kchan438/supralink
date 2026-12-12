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
from test_replay import EXCHANGE_OFFSET, IGNITION_OFFSET, CYLINDER_GROUP, EXCHANGE, FRAME, OIL_GROUP, OVERVIEW_GROUP, RAIL_GROUP, packets


# Change these signals on every read so repeated snapshots cannot hide old data.
SIGNALS = {
    "boost": (0, "224205"), "rpm": (1, "224807"), "pedal": (2, "225545"),
    "oil": (18, "224436"), "manifold": (24, "224a2d"),
    "rail_actual": (39, "225658"), "rail_target": (40, "2256c1"),
    **{f"ign{i}": (25 + i, req) for i, req in enumerate(
        ("224a49", "224a4a", "224a4c", "224a4d", "224a4e", "224a4f",
         "225624", "2259fa", "2259fd"))},
}
CYLINDERS = tuple(SIGNALS[f"ign{i}"][1] for i in range(6))
CYLINDER_BITS = 63 << 25
IGNITION = struct.Struct("<QQ7d")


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
            received = time.monotonic()
            if addr == 0x12 and pid in (OVERVIEW_GROUP, OIL_GROUP, CYLINDER_GROUP, RAIL_GROUP):
                did_count = (len(pid) - 2) // 4
                if self.server.single_only:
                    reply = bytes.fromhex("7f2231")
                else:
                    reply = b"\x62" + b"".join(grouped_reading(addr, "22" + pid[i:i+4])
                                                for i in range(2, len(pid), 4))
            elif addr == 0x12 and pid in getattr(self.server, "reject_once", set()):
                self.server.reject_once.remove(pid)
                reply = bytes.fromhex("7f2231")
            elif addr == 0x12 and pid == getattr(self.server, "single_nrc", None):
                reply = bytes.fromhex("7f2231")
            else:
                reply = reading(addr, pid)
            time.sleep(self.reply_delay(pid, did_count))
            body = bytes((addr, req[0])) + reply
            self.wfile.write(struct.pack(">IH", len(body), 1) + body)
            if hasattr(self.server, "trace"):
                self.server.trace.append((pid, received, time.monotonic()))


def p95(samples):
    return sorted(samples)[math.ceil(.95 * len(samples)) - 1]


def cylinder_cadence(child, server, seconds=4):
    """Measure native publication intervals and first-request-to-last-reply sweep time."""
    server.trace = []
    child.stdin.write(bytes([3]))
    valid_times = [[] for _ in CYLINDERS]
    comparisons = []
    cutoff = time.monotonic() + .6
    while time.monotonic() < cutoff + seconds:
        if not select.select([child.stdout], [], [], 2)[0]:
            raise AssertionError("collector stopped publishing ignition data")
        packet = child.stdout.read(FRAME.size)
        if struct.unpack_from("<I", packet, 20)[0] != 3 or time.monotonic() < cutoff:
            continue
        timestamp, valid, *_ = FRAME.unpack(packet)
        updated, _, _ = EXCHANGE.unpack_from(packet, EXCHANGE_OFFSET)
        sweep_time, comparable, *_ = IGNITION.unpack_from(packet, IGNITION_OFFSET)
        for i, times in enumerate(valid_times):
            if valid & updated & (1 << (25 + i)):
                times.append(timestamp)
        if comparable and sweep_time and (not comparisons or comparisons[-1] != sweep_time):
            comparisons.append(sweep_time)
    first = None
    seen = set()
    spans = []
    for pid, started, finished in server.trace:
        if started < cutoff:
            continue
        if pid == CYLINDER_GROUP and not server.single_only:
            spans.append(1000 * (finished - started))
            first, seen = None, set()
        elif pid in CYLINDERS:
            if pid == CYLINDERS[0]:
                first, seen = started, set()
            if first is None:
                continue
            seen.add(pid)
            if len(seen) == 6:
                spans.append(1000 * (finished - first))
                first, seen = None, set()
    def interval(times):
        assert len(times) >= 3, f"too few fresh updates: {times}"
        return p95([b-a for a, b in zip(times, times[1:])])
    assert len(spans) >= 3, "fewer than three six-cylinder sweeps"
    gaps = [interval(times) for times in valid_times]
    comparison_gap = interval(comparisons) if len(comparisons) >= 3 else None
    print(f"Cylinder p95 (ms): individual {gaps}, full sweep {p95(spans):.1f}, "
          f"valid comparison interval {comparison_gap}", flush=True)
    return gaps, p95(spans), comparison_gap


def check_cylinder_comparisons(collector, server):
    server.single_only = False
    server.per_did = False
    server.delay = .005
    server.group_delay = None
    server.slow_once = set()
    server.requests = []
    server.group_unavailable = None
    with subprocess.Popen([collector], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as child:
        def observe(predicate):
            for packet in packets(child.stdout, timeout=3):
                _, valid, *_ = FRAME.unpack(packet)
                updated, _, _ = EXCHANGE.unpack_from(packet, EXCHANGE_OFFSET)
                sweep, comparable, *_ = IGNITION.unpack_from(packet, IGNITION_OFFSET)
                if predicate(updated, valid & CYLINDER_BITS, sweep, comparable):
                    return
        try:
            child.stdin.write(bytes([3]))
            def complete(updated, valid, sweep, comparable):
                return updated == valid == CYLINDER_BITS and sweep and comparable == 63
            observe(complete)
            server.group_delay = .150
            observe(lambda updated, valid, sweep, _: updated == valid == CYLINDER_BITS and not sweep)
            server.group_delay = None
            observe(complete)
            server.group_unavailable = CYLINDERS[2]
            observe(lambda updated, valid, sweep, _: updated == CYLINDER_BITS and
                    valid == (CYLINDER_BITS ^ (1 << 27)) and not sweep)
            # On repeated partial groups, the working single requests recover
            # both the missing raw angle and the complete six-way comparison.
            observe(lambda updated, valid, sweep, comparable: updated == 1 << 30 and
                    valid == CYLINDER_BITS and sweep and comparable == 63)
        finally:
            child.terminate()
    print("PASS: partial and slow cylinder groups withhold comparisons; working single reads recover")


def check_partial_rail_group(collector, server):
    server.single_only = False
    server.per_did = False
    server.group_delay = None
    server.delay = .005
    server.group_unavailable = "2256c1"
    actual, target = 1 << 39, 1 << 40
    pair = actual | target
    try:
        for group_only_actual in (False, True):
            server.reject_once = {"2256c1"}
            server.single_nrc = "225658" if group_only_actual else None
            server.requests = []
            with subprocess.Popen([collector], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as child:
                try:
                    child.stdin.write(bytes([2]))
                    partial = False
                    recovered = False
                    refreshes = {actual: 0, target: 0}
                    for packet in packets(child.stdout, timeout=6):
                        _, valid, *_ = FRAME.unpack(packet)
                        updated, _, _ = EXCHANGE.unpack_from(packet, EXCHANGE_OFFSET)
                        if updated == pair and valid & pair == actual:
                            partial = True
                        if partial and updated == target and valid & pair == pair:
                            recovered = True
                        if recovered and updated & pair:
                            assert valid & pair == pair, "working rail value disappeared during split reads"
                            for channel in refreshes:
                                if updated & channel:
                                    refreshes[channel] += 1
                            if min(refreshes.values()) >= 3:
                                break
                finally:
                    child.terminate()
    finally:
        server.single_nrc = server.group_unavailable = None
        server.reject_once = set()
    print("PASS: rail target recovers from a refused first read, including when only a group supplies actual")


def check_flow_disconnect(collector, server):
    server.disconnect_after = "224521"
    flow = 1 << 42
    rails = (1 << 39) | (1 << 40)
    with subprocess.Popen([collector], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as child:
        try:
            child.stdin.write(bytes([2]))
            recovered_at = None
            for packet in packets(child.stdout):
                stamp, valid, *_ = FRAME.unpack(packet)
                updated, link, _ = EXCHANGE.unpack_from(packet, EXCHANGE_OFFSET)
                if link < 2:
                    continue
                assert not (updated & flow), "flow retried on the failed visit"
                if valid & rails == rails and updated & rails:
                    if recovered_at is None:
                        recovered_at = stamp
                    if stamp - recovered_at >= 1200:
                        break
            child.stdin.write(bytes([1]))
            for packet in packets(child.stdout):
                if struct.unpack_from("<I", packet, 20)[0] == 1:
                    break
            child.stdin.write(bytes([2]))
            for packet in packets(child.stdout):
                _, valid, *values = FRAME.unpack(packet)
                if valid & flow:
                    assert math.isclose(values[42], 12.3)
                    break
        finally:
            child.terminate()
            server.disconnect_after = None
    print("PASS: fuel flow disconnect permits rail recovery and retries on next page visit")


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
             (4, OIL_GROUP, ("rpm", "oil")))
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
                        if page == 4:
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
                        if mode == "partial group savings" and page == 4:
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
                _, acknowledged = measure(child, 4, names, seconds=2)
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
    parser.add_argument("--cylinders-only", action="store_true")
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
            check_cylinder_comparisons(args.collector.resolve(), server)
            check_partial_rail_group(args.collector.resolve(), server)
            check_flow_disconnect(args.collector.resolve(), server)
            raise SystemExit
        with subprocess.Popen([args.collector.resolve()], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, bufsize=0) as child:
            failures = []
            try:
                gaps, span, comparison_gap = cylinder_cadence(child, server)
                if not (args.single_only or args.per_did) and args.reply_ms == 10:
                    if max(gaps) > 60 or span > 40 or comparison_gap is None or comparison_gap > 60:
                        failures.append("six-cylinder polling fell behind the fast gauges")
                if args.single_only and args.reply_ms == 20 and (comparison_gap is None or comparison_gap > 240):
                    failures.append("individual cylinder sweeps stopped providing fresh comparisons")
                if args.cylinders_only:
                    assert args.report_only or not failures, failures
                    raise SystemExit
                # At 20 ms, three separate reads alone exceed a 50 ms budget.
                # Protect boost and shift-light RPM when the single-read link fills.
                separate_reads = args.single_only or args.per_did
                if separate_reads and args.reply_ms > 10:
                    overview = {"boost": 85, "rpm": 85, "oil": 350}
                else:
                    limit = 60 if separate_reads or args.reply_ms > 10 else 40
                    overview = dict.fromkeys(("boost", "rpm", "oil"), limit)
                oil_rpm_limit = 55 if separate_reads and args.reply_ms > 10 else 40
                # Separate rail reads share the link with reserved manifold turns.
                # Allow one extra 250 ms period at p95 on that path.
                rail_limit = 500 if separate_reads else 350
                for page, limits in ((0, overview),
                                     (1, {"rpm": oil_rpm_limit, "oil": 90}),
                                     (4, {"rpm": oil_rpm_limit, "oil": 90}),
                                     (2, {"manifold": 45, "rail_actual": rail_limit, "rail_target": rail_limit}),
                                     (3, {f"ign{i}": 240 for i in range(9)})):
                    results, acknowledged = measure(child, page, limits)
                    print(f"page {page} p95 change intervals (ms): {results}", flush=True)
                    if not acknowledged:
                        failures.append(f"missing page {page} acknowledgement")
                    failures.extend((page, name, ms) for name, ms in results.items()
                                    if ms > limits[name])
            finally:
                child.terminate()
            assert args.report_only or not failures, f"slow signals: {failures}"
