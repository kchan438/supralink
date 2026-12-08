"""Exercise native iDrive controls on an already running local English F32 guest."""
import argparse
from dataclasses import dataclass
from datetime import datetime
from http.client import HTTPConnection
from io import BytesIO
import json
import math
from pathlib import Path
import runpy
import socket
import time
from xml.etree import ElementTree as ET
from zipfile import ZipFile

from PIL import Image, ImageChops, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / "native/supralink"
PAGES = ("Overview", "Oil & Cooling", "Intake", "Ignition", "G Meter")


@dataclass(frozen=True)
class Layout:
    name: str
    body: tuple[int, int, int, int]
    centers: tuple[int, ...]
    footer_y: int


# Five-tab centers projected onto the standard and fullscreen F32 canvases.
STANDARD = Layout("standard", (181, 67, 1223, 423), (531, 617, 702, 787, 873), 443)
FULL = Layout("fullscreen", (0, 0, 1280, 430), (430, 535, 640, 745, 850), 455)
HOME_CAPTION = (558, 23, 615, 48)  # AFR on both Overview backplates
TOPIC_CAPTION = (28, 20, 385, 50)


def ink(image):
    return image.convert("L").point(lambda value: 255 if value > 76 else 0)


def coverage(mask, other):
    # QNX Screen and RHMI resample their text edges differently.
    overlap = ImageChops.darker(mask, other.filter(ImageFilter.MaxFilter(3)))
    return overlap.histogram()[255] / max(1, mask.histogram()[255])


class PageArt:
    def __init__(self):
        archive = ROOT / "installer/payload/BoostDeck/BoostDeck_ALL_Images.zip"
        with ZipFile(archive) as images, Image.open(BytesIO(images.read("5100.png"))) as home:
            self.captions = [ink(home.crop(HOME_CAPTION))]
        for page in range(1, len(PAGES)):
            with Image.open(NATIVE / f"artwork/page-{page}.png") as art:
                self.captions.append(ink(art.crop(TOPIC_CAPTION)))

    def body(self, screen, layout):
        body = screen.crop(layout.body).resize((1172, 400))
        home, topic = ink(body.crop(HOME_CAPTION)), ink(body.crop(TOPIC_CAPTION))
        matches = []
        for page, reference in enumerate(self.captions):
            actual = home if page == 0 else topic
            if min(coverage(reference, actual), coverage(actual, reference)) >= 0.90:
                matches.append(page)
        return matches[0] if len(matches) == 1 else None


def footer(screen, layout):
    matches = []
    for page, x in enumerate(layout.centers):
        y = layout.footer_y
        patch = screen.crop((x-24, y-15, x+24, y+15))
        counts = patch.getcolors(maxcolors=patch.width * patch.height)
        fill = sum(n for n, (r, g, b) in counts if abs(r-10) <= 2 and abs(g-43) <= 2 and abs(b-57) <= 2)
        if fill > 100:
            matches.append(page)
    return matches[0] if len(matches) == 1 else None


def menu(screen):
    # Match the extent of the stationary English native header, away from
    # the footer. Exclude moving or partly painted titles during transitions.
    box = ink(screen.crop((100, 10, 400, 48))).getbbox()
    if box:
        for label, expected in (("Options", (6, 7, 120, 36)), ("My Vehicle", (7, 7, 163, 36))):
            if all(abs(a-b) <= 2 for a, b in zip(box, expected)):
                return label
    return None


def option_focus(screen):
    # The factory Options cursor paints an orange strip beside the focused row.
    centers = (87, 157, 228, 300, 371, 443)
    for row, y in enumerate(centers):
        patch = screen.crop((155, y-13, 169, y+13))
        if any(r > 155 and r > 1.15*g and g > 1.25*b for _, (r, g, b) in patch.getcolors(400)):
            return row
    return None


class Guest:
    def __init__(self, args):
        self.port = args.control_port
        touch_type = runpy.run_path(str(args.cid_tool))["CidTouch"]
        self.art = PageArt()
        self.timeout = args.timeout
        self.evidence = args.evidence
        self.evidence.mkdir(parents=True, exist_ok=False)
        self.count = 0
        self.last = None
        self.cid_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.contact = touch_type(self.cid_socket, args.cid_port)

    def close(self):
        self.cid_socket.close()

    def request(self, path, body=None):
        # Direct loopback HTTP only. Never follow redirects or environment proxies.
        connection = HTTPConnection("127.0.0.1", self.port, timeout=8)
        try:
            payload = json.dumps(body).encode() if body is not None else None
            connection.request("POST" if payload is not None else "GET", "/api/v1/" + path,
                               payload, {"Content-Type": "application/json"} if payload else {})
            response = connection.getresponse()
            if response.status != 200:
                raise RuntimeError(f"Local emulator {path} returned HTTP {response.status}")
            return response.read()
        finally:
            connection.close()

    def screenshot(self):
        with Image.open(BytesIO(self.request("screen.png"))) as image:
            self.last = image.convert("RGB")
        if self.last.size != (1280, 480):
            raise RuntimeError(f"Expected a 1280 x 480 F32 display, got {self.last.size}")
        return self.last

    def key(self, *keys, delay=400):
        result = json.loads(self.request("press", {"keys": keys, "delay_ms": delay}))
        if result.get("pressed") != len(keys):
            raise RuntimeError(f"Native controller did not accept {keys}: {result}")

    def tap(self, layout, page, offset=(0, 0)):
        x, y = layout.centers[page] + offset[0], layout.footer_y + offset[1]
        print(f"Tap {PAGES[page]} at ({x}, {y})", flush=True)
        self.touch(x, y)

    def touch(self, x, y, end_x=None, step_seconds=0.02):
        # Use Bimmulator's native CID reports for both taps and drags.
        self.contact.report((x, y), 1)
        try:
            if end_x is None:
                time.sleep(0.15)
            else:
                for step in range(1, 9):
                    time.sleep(step_seconds)
                    self.contact.report((x + round((end_x - x) * step / 8), y), 2)
        finally:
            self.contact.release()

    def body_swipes(self, layout, start):
        if start != 0:
            self.tap(layout, 0)
        self.page(layout.name + "-swipe-start", layout, 0)
        left, top, right, bottom = layout.body
        mid_x, mid_y = (left + right) // 2, (top + bottom) // 2
        span = (right - left) // 5
        last = len(PAGES) - 1
        # Start and finish each drag in the middle of the gauges, above the footer.
        # Repeat at both boundaries so clamping cannot be confused with wraparound.
        for direction, delta, targets in (
            ("right", span, (0,)),
            ("left", -span, (*range(1, last + 1), last)),
            ("right", span, range(last - 1, -1, -1)),
        ):
            for step, target in enumerate(targets):
                # On T24081I the factory scene distinguishes a flick from a slow drag.
                # Exercise both cadences in each direction during the page traversal.
                pace, step_seconds = ("slow", 0.065) if step % 2 else ("fast", 0.02)
                if direction == "left" and target == 2:
                    # Start this slow Oil-to-Intake drag on the oil temperature reading.
                    y = top + round((bottom - top) * 208 / 400)
                    self.touch(left + round((right - left) * 350 / 1172), y,
                               left + round((right - left) * 95 / 1172), step_seconds)
                else:
                    self.touch(mid_x - delta, mid_y, mid_x + delta, step_seconds)
                self.page(f"{layout.name}-swipe-{direction}-{pace}-{step}-to-{target}", layout, target)
        # Test an interior page so either accidental direction is observable.
        self.tap(layout, 1)
        self.page(layout.name + "-short-drag-start", layout, 1)
        self.touch(mid_x - 6, mid_y, mid_x + 6)
        self.page(layout.name + "-short-drag", layout, 1)
        if start != 1:
            self.tap(layout, start)
            self.page(layout.name + "-after-swipes", layout, start)

    def body_focus(self, layout, start):
        if start:
            self.tap(layout, 0)
            self.page(layout.name + "-body-focus-start", layout, 0)
        left, top, right, bottom = layout.body
        # Each control is tapped twice to restore its original temperature unit.
        for attempt in (1, 2):
            for page, x, y, key in ((1, 587, 253, "next"), (0, 923, 101, "prev")):
                self.touch(left + round(x * (right-left)/1172), top + round(y * (bottom-top)/400))
                self.key(key)
                self.page(f"{layout.name}-body-{key}-{attempt}", layout, page)
        if start:
            self.tap(layout, start)
            self.page(layout.name + "-body-focus-restore", layout, start)

    def wait(self, label, read, expected, stable=0):
        begin = time.monotonic()
        history = []
        matched_since = None
        while True:
            screen = self.screenshot()
            actual = read(screen)
            elapsed = time.monotonic() - begin
            if not history or history[-1]["observed"] != actual:
                history.append({"seconds": round(elapsed, 3), "observed": actual})
            if actual != expected:
                matched_since = None
            elif matched_since is None:
                matched_since = elapsed
            passed = matched_since is not None and elapsed - matched_since >= stable
            if passed or elapsed >= self.timeout:
                with (self.evidence / "transitions.jsonl").open("a", encoding="utf-8") as log:
                    print(json.dumps({"step": label, "expected": expected, "observations": history,
                                      "seconds": round(elapsed, 3), "passed": passed}), file=log)
            if passed:
                self.count += 1
                screen.save(self.evidence / f"{self.count:02d}-{label}.png")
                print(f"PASS {label}", flush=True)
                return
            if elapsed >= self.timeout:
                raise RuntimeError(f"{label}: expected {expected!r}, last observed {actual!r}")
            time.sleep(0.12)

    def page(self, label, layout, target):
        self.wait(label, lambda im: (self.art.body(im, layout), footer(im, layout)), (target, target), stable=0.45)

    def options(self, layout):
        self.key("options")
        self.wait(layout.name + "-options", menu, "Options")

    def toggle(self, layout, next_layout, page):
        self.options(layout)
        self.wait(layout.name + "-options-focus", lambda im: option_focus(im) is not None, True)
        # The English F32 fixture prepends its display-off command to the app rows.
        xml = ET.parse(ROOT / "installer/payload/BoostDeck/BoostDeck.xml")
        rows = xml.findall(".//hmiState[@id='100']/optionComponents/*")
        fullscreen_row = 1 + [row.get("id") for row in rows].index("302")
        for _ in range(6):
            screen = self.screenshot()
            row = option_focus(screen)
            if row == fullscreen_row:
                break
            if row is None:
                raise RuntimeError("Native Options cursor is missing")
            direction = 1 if row < fullscreen_row else -1
            self.key("next" if direction > 0 else "prev")
            self.wait(f"{layout.name}-option-row-{row + direction}", option_focus, row + direction)
        else:
            raise RuntimeError("Fullscreen checkbox did not receive focus")
        self.key("push")
        self.key("back")
        self.page(next_layout.name + "-after-toggle", next_layout, page)

    def exercise(self, layout, start):
        self.body_swipes(layout, start)
        # Every tab must receive its own tap from a different page. Change
        # direction across the strip so a one-page swipe cannot imitate a tap.
        targets = [(start + offset) % len(PAGES) for offset in (2, 4, 1, 3, 0)]
        offsets = ((-7, 0), (0, -4), (7, 0), (0, 4), (-5, 3))
        for target, offset in zip(targets, offsets):
            self.tap(layout, target, offset)
            self.page(f"{layout.name}-tap-{target}", layout, target)
        self.body_focus(layout, start)
        direction = 1 if start < len(PAGES) - 1 else -1
        self.key("next" if direction == 1 else "prev")
        self.page(layout.name + "-knob-out", layout, start + direction)
        self.key("prev" if direction == 1 else "next")
        self.page(layout.name + "-knob-return", layout, start)
        delta, forward, reverse = (1, "next", "prev") if start <= len(PAGES) - 3 else (-1, "prev", "next")
        self.key(forward, forward, reverse, delay=100)
        self.page(layout.name + "-knob-reversal", layout, start + delta)
        self.options(layout)
        self.key("back")
        self.page(layout.name + "-options-back", layout, start + delta)
        reopen_page = len(PAGES) - 1 if start != len(PAGES) - 1 else 1
        self.tap(layout, reopen_page)
        self.page(layout.name + "-before-exit", layout, reopen_page)
        self.key("back")
        self.wait(layout.name + "-exit", menu, "My Vehicle")
        self.key("push")
        self.page(layout.name + "-reopen", layout, reopen_page)
        self.tap(layout, start)
        self.page(layout.name + "-reopen-tap", layout, start)

    def run(self):
        screen = self.screenshot()
        for layout in (STANDARD, FULL):
            start = footer(screen, layout)
            if start is not None and self.art.body(screen, layout) == start:
                break
        else:
            raise RuntimeError("Open a settled SupraLink dashboard on the local F32 emulator first")
        other = FULL if layout == STANDARD else STANDARD
        self.exercise(layout, start)
        self.toggle(layout, other, start)
        self.exercise(other, start)
        self.toggle(other, layout, start)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--control-port", type=int, required=True, help="loopback HMI remote HTTP port")
    parser.add_argument("--cid-port", type=int, required=True, help="loopback UDP CID forwarding port")
    parser.add_argument("--cid-tool", type=Path, required=True, help="Bimmulator runtime/tools/idrive-cid-input.py")
    parser.add_argument("--timeout", type=float, default=12, help="seconds per expected screen transition")
    parser.add_argument("--evidence", type=Path, default=ROOT / "build/tests" / datetime.now().strftime("idrive-navigation-%Y%m%d-%H%M%S"),
                        help="new directory for passing frames and the last failing frame")
    args = parser.parse_args()
    if not all(0 < port < 65536 for port in (args.control_port, args.cid_port)) or not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("Expected TCP/UDP ports 1 to 65535 and a finite positive timeout")
    if not args.cid_tool.is_file():
        parser.error("The selected Bimmulator CID input tool does not exist")
    guest = Guest(args)
    print("Emulator navigation evidence:", guest.evidence, flush=True)
    try:
        guest.run()
    except (OSError, RuntimeError, ValueError) as exc:
        if guest.last is not None:
            guest.last.save(guest.evidence / "failed.png")
        parser.exit(1, f"FAIL {exc}\n")
    finally:
        guest.close()
    print(f"Passed {guest.count} screen checks; restored initial dashboard mode and page.")


if __name__ == "__main__":
    main()
