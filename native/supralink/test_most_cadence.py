"""Report foreground MOST response gaps using the production collector with a virtual clock."""
import argparse
import statistics
import subprocess
import tempfile
from pathlib import Path

PAGES = ["Overview", "Oil & Cooling", "Intake", "Ignition", "G-meter"]


def measure(executable, page, cost):
    rows = subprocess.check_output([executable, str(page), str(cost)], text=True)
    targets = {}
    readings = {}
    for row in rows.splitlines():
        if row.startswith("D "):
            _, ch, did, period = row.split()
            targets[int(ch)] = (did, period)
            readings[int(ch)] = []
            continue
        time, updated, valid = map(int, row.split())
        for ch, stamps in readings.items():
            if updated & (1 << ch):
                assert valid & (1 << ch), (page, ch, time)
                stamps.append(time)
    for ch, (did, requested) in targets.items():
        times = readings[ch]
        gaps = [(b - a) for a, b in zip(times, times[1:])]
        warm = [gap for t, gap in zip(times, gaps) if t >= 60000]
        assert warm, (page, did, "no steady-state samples")
        if cost in (200, 300) and did in {"5889", "4436"}:
            assert max(gaps) <= 2500, (page, did, max(gaps))
        if page == 0 and did == "4807":
            assert max(gaps) <= max(40 + cost, 3 * cost), ("shift-light RPM", cost, max(gaps))
        print(f"{PAGES[page]},{did},{requested},{times[0]},"
              f"{statistics.median(warm):g},{max(warm)},{1000/statistics.mean(warm):.3f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reply-ms", type=int, default=300)
    args = parser.parse_args()
    if args.reply_ms <= 0:
        parser.error("reply time must be positive")
    with tempfile.TemporaryDirectory() as tmp:
        executable = Path(tmp) / "cadence"
        subprocess.run(["cc", "-O2", "-std=c99", "-Wall", "-Wextra", "-Werror",
                        "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
                        str(Path(__file__).with_suffix(".c")), "-pthread", "-o", str(executable)],
                       check=True)
        print("Page,DID,Target ms,First reply ms,Median gap ms,Worst gap ms,Mean Hz")
        for page in range(len(PAGES)):
            measure(executable, page, args.reply_ms)
        if args.reply_ms in (200, 300):
            display = Path(tmp) / "display"
            subprocess.run(["c++", "-std=gnu++98", "-O2", "-Wall", "-Wextra", "-Werror",
                            str(Path(__file__).with_name("test_most_display.cpp")), "-o", str(display)],
                           check=True)
            for start, end in ((0, 1), (1, 0), (0, 4), (4, 0), (1, 4), (4, 1)):
                # Select during an exchange, including the Oil -> Overview regression.
                for when in (70750, 71150, 71750):
                    frames = subprocess.check_output([executable, str(start), str(args.reply_ms),
                                                      str(end), str(when)])
                    subprocess.run([display, str(start), str(end), str(when)], input=frames, check=True)
