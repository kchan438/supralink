"""Check the drive watch: spare turns read the watched values of other pages."""
import argparse
from pathlib import Path
import select
import socketserver
import struct
import subprocess
import threading
import time

from test_latency import IGNITION, PacedECU
from test_replay import EXCHANGE_OFFSET, IGNITION_OFFSET, EXCHANGE, FRAME

PAGES = {1: (1, 7, 18, 8, 19, 34, 35, 36, 37), 2: (0, 1, 4, 5, 6, 24, *range(38, 42))}
WATCH = {"boost": 0, "rpm": 1, "intake": 5, "oil": 7, "coolant": 8, "transmission": 9,
         "oil pressure": 18, "radiator": 19}
CYLINDERS = 63 << 25
CONTROL_FULL_LOAD, CONTROL_PART_LOAD = 0x80, 0x81


def frames(child, page, seconds):
    child.stdin.write(bytes([page]))
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if not select.select([child.stdout], [], [], 2)[0]:
            raise AssertionError("collector stopped publishing")
        packet = child.stdout.read(FRAME.size)
        if struct.unpack_from("<I", packet, 20)[0] != page:
            continue
        timestamp, valid, *_ = FRAME.unpack(packet)
        updated, _, _ = EXCHANGE.unpack_from(packet, EXCHANGE_OFFSET)
        sweep, comparable, *_ = IGNITION.unpack_from(packet, IGNITION_OFFSET)
        yield timestamp, valid, updated, sweep, comparable


def check(child, page, seconds, cylinders):
    """Watch one page until every hidden watch value was read, or for seconds."""
    mask = sum(1 << bit for bit in PAGES[page])
    hidden = [name for name, bit in WATCH.items() if not mask & (1 << bit)]
    wanted = sum(1 << WATCH[name] for name in hidden)
    seen = 0
    pressure, rpm, sweeps = [], [], set()
    started = time.monotonic()
    for timestamp, valid, updated, sweep, comparable in frames(child, page, seconds):
        # Every other snapshot carries exactly the page's own channels.
        stray = valid & ~(mask | updated)
        assert not stray, f"page {page}: watch value 0x{stray:x} outlived its own read"
        fresh = valid & updated
        seen |= fresh & ~mask
        if fresh & (1 << 18):
            pressure.append(timestamp)
        if fresh & (1 << 1):
            rpm.append(timestamp)
        if sweep and comparable and fresh & CYLINDERS:
            sweeps.add(sweep)
        last = timestamp
        paired = "oil pressure" not in hidden or (pressure and rpm and rpm[-1] >= pressure[-1])
        if cylinders and (seen & wanted) == wanted and len(sweeps) >= 2 and paired:
            break
    missing = [name for name in hidden if not seen & (1 << WATCH[name])]
    assert not missing, f"page {page} never read {missing} in the background"
    if "oil pressure" in hidden:
        unpaired = [t for t in pressure if t < last - 400 and not any(0 <= r - t <= 400 for r in rpm)]
        assert not unpaired, f"page {page}: oil pressure without engine speed at {unpaired}"
    if cylinders:
        assert len(sweeps) >= 2, f"page {page}: {len(sweeps)} background ignition comparisons"
    else:
        assert not seen & CYLINDERS, f"page {page} swept the cylinders between its fast gauges"
    return len(sweeps), time.monotonic() - started


def sweep_gap(child, page, seconds, load):
    """Median time between background ignition comparisons at a pedal state."""
    child.stdin.write(bytes([load]))
    times = []
    for timestamp, valid, updated, sweep, comparable in frames(child, page, seconds):
        if sweep and comparable and valid & updated & CYLINDERS and sweep not in times:
            times.append(sweep)
    gaps = sorted(b - a for a, b in zip(times, times[1:]))
    assert len(gaps) >= 2, f"page {page}: {len(times)} background ignition comparisons"
    return gaps[len(gaps) // 2]


def main(collector):
    class Server(socketserver.ThreadingTCPServer):
        allow_reuse_address = True
        daemon_threads = True
    with Server(("127.0.0.1", 46801), PacedECU) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        # The rail pair confirms grouped support on Intake & Fuel. Oil &
        # Cooling also has its own group. Both pages lend spare turns to the
        # watched values of other pages, including cylinder comparisons.
        # Separate: six cylinder reads would hold the link between the fast
        # gauges of both detail pages, so neither sweeps in the background.
        for single_only, delay, plan in ((False, .010, ((2, 14, True), (1, 14, True), (2, 14, True))),
                                         (True, .020, ((1, 14, False), (2, 16, False)))):
            server.single_only, server.per_did, server.delay = single_only, False, delay
            with subprocess.Popen([collector], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as child:
                try:
                    for page, seconds, cylinders in plan:
                        sweeps, elapsed = check(child, page, seconds, cylinders)
                        mode = "separate" if single_only else "grouped"
                        print(f"{mode} reads, page {page}: all watched values in {elapsed:.1f} s, "
                              f"{sweeps} ignition comparisons", flush=True)
                    if not single_only:
                        # The busiest page: oil pressure and engine speed every 20 ms.
                        part = sweep_gap(child, 1, 6, CONTROL_PART_LOAD)
                        full = sweep_gap(child, 1, 4, CONTROL_FULL_LOAD)
                        back = sweep_gap(child, 1, 6, CONTROL_PART_LOAD)
                        print(f"grouped reads, page 1: a hidden cylinder sweep every {part} ms, "
                              f"{full} ms at full load, then {back} ms", flush=True)
                        assert part >= 900 and back >= 900, (part, back)
                        assert full <= 400, full
                finally:
                    child.terminate()
    print("PASS: spare turns read the other pages' watched values; a watch value is valid only in its own snapshot; "
          "full load sweeps the hidden cylinders every 250 ms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("collector", type=Path)
    main(parser.parse_args().collector.resolve())
