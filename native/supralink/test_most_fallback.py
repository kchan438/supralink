"""Exercise the production collector loop with a loopback HSFZ gateway and fake DSI."""
import argparse
from contextlib import contextmanager
import os
from pathlib import Path
import queue
import socket
import struct
import subprocess
import tempfile
import threading
import time

from fixture import Gateway, Handler
from test_replay import FRAME

RPM = 1 << 1
MOST_SOURCE = 1 << 8


class SwitchableGateway(Handler):
    def response(self, target, req, mode):
        if target == 0x29 and req == "22dc98" and self.server.chassis_delay:
            self.server.delayed.put(time.monotonic_ns() // 1_000_000)
            self.server.finished.wait(self.server.chassis_delay)
        return super().response(target, req, mode)

    def handle(self):
        with self.server.lock:
            if self.server.finished.is_set():
                return
            self.server.clients.add(self.request)
        try:
            super().handle()
        except (ConnectionResetError, BrokenPipeError):
            pass
        finally:
            with self.server.lock:
                self.server.clients.discard(self.request)


class SingleTesterGateway(SwitchableGateway):
    """As on the car: a second HSFZ connection gets no DME reply to a tuning request."""

    def response(self, target, req, mode):
        if target == 0x12 and req.startswith("2f01"):
            with self.server.lock:
                alone = len(self.server.clients) == 1
            self.server.tuning.put(alone)
            return bytes.fromhex("6f" + req[2:]) if alone else None
        return super().response(target, req, mode)


class TestGateway(Gateway):
    daemon_threads = False


@contextmanager
def gateway(*, chassis_delay=0, handler=SwitchableGateway):
    with tempfile.TemporaryDirectory() as tmp, TestGateway(("127.0.0.1", 46801), handler) as server:
        server.chassis_delay = chassis_delay
        server.tuning = queue.Queue()
        server.delayed = queue.Queue()
        server.clients = set()
        server.lock = threading.Lock()
        server.finished = threading.Event()
        server.phase = Path(tmp) / "phase"
        server.phase.write_text("0")
        server.seen = set()
        server.trace = Path(tmp) / "requests"
        thread = threading.Thread(target=server.serve_forever)
        thread.start()
        try:
            yield server
        finally:
            server.finished.set()
            server.shutdown()
            thread.join()
            with server.lock:
                for client in server.clients:
                    try:
                        client.shutdown(socket.SHUT_RDWR)
                    except OSError:
                        pass  # Peer already disconnected.


@contextmanager
def worker(executable, fake, args=(), frame=FRAME, delay_ms=0):
    env = dict(os.environ)
    env.pop("ID6_FAKE_MOST", None)
    if fake:
        env["ID6_FAKE_MOST"] = fake
    env["ID6_FAKE_MOST_DELAY_MS"] = str(delay_ms)
    with subprocess.Popen([executable, *args], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, env=env) as child:
        frames, logs = queue.Queue(), queue.Queue()

        def snapshots():
            while packet := child.stdout.read(frame.size):
                if len(packet) != frame.size:
                    break
                values = frame.unpack(packet)
                if frame is FRAME:
                    source_flags, = struct.unpack_from("<I", packet, 16)
                    values = (*values, source_flags)
                frames.put(values)

        def log_lines():
            for line in child.stderr:
                logs.put(line)

        readers = [threading.Thread(target=snapshots), threading.Thread(target=log_lines)]
        for reader in readers:
            reader.start()
        try:
            yield frames, logs
        finally:
            if child.poll() is None:
                child.terminate()
            try:
                child.wait(timeout=6)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait()
                raise
            for reader in readers:
                reader.join()


def wait_for(events, predicate, timeout=15):
    deadline = time.monotonic() + timeout
    while (remaining := deadline - time.monotonic()) > 0:
        try:
            event = events.get(timeout=remaining)
        except queue.Empty:
            break
        if predicate(event):
            return event
    raise AssertionError("Timed out waiting for " + predicate.__name__)


def full_hsfz(frame):
    return frame[1] == (((1 << 19) - 1) & ~12) and frame[3] == 5000


def dme_over_most(frame):
    _, valid, *values = frame
    # RPM and transmission have unique fake-MOST values. DSC brake and all
    # eight wheel readings must clear across the transport change. The fake DME
    # also refuses oil pressure, which was valid before switching transports.
    chassis = 1 << 3 | 0xff << 10
    unavailable = chassis | 1 << 18
    required = RPM | 1 << 9
    return (frame[-1] & MOST_SOURCE and valid & required == required and not valid & unavailable
            and values[1] == 2500 and values[9] == 87)


def most_rpm(frame):
    return frame[-1] & MOST_SOURCE and frame[1] & RPM and frame[3] == 2500


def describe_frame(frame, began):
    source = "MOST" if frame[-1] & MOST_SOURCE else "HSFZ"
    rpm = frame[3] if frame[1] & RPM else "unavailable"
    return f"t={frame[0] - began:+d} ms, {source}, RPM {rpm}, valid=0x{frame[1]:x}"


def continuous_frames(frames, began, duration_ms, has_telemetry):
    previous = wait_for(frames, lambda frame: frame[0] >= began - 250)
    assert previous[0] <= began and has_telemetry(previous), (
        f"Expected live DME telemetry before the probe, got {describe_frame(previous, began)}")
    while previous[0] < began + duration_ms:
        frame = frames.get(timeout=3)
        assert has_telemetry(frame), f"Unexpected DME telemetry during delayed exchange: {describe_frame(frame, began)}"
        gap = frame[0] - previous[0]
        assert gap <= 250, f"Collector gap {gap} ms after {describe_frame(previous, began)}"
        previous = frame


def chassis_timeout(executable):
    with gateway(chassis_delay=.45) as server, worker(executable, "up", ["--transport","hsfz"]) as (frames, _):
        began = server.delayed.get(timeout=5)
        # RPM is briefly unavailable in the first snapshot of a new socket.
        # Every test-window snapshot must still be from HSFZ.
        def hsfz(frame):
            return not frame[-1] & MOST_SOURCE and (not frame[1] & RPM or frame[3] == 5000)

        continuous_frames(frames, began, 2000, hsfz)
        wait_for(frames, lambda frame: frame[1] & RPM and frame[3] == 5000, timeout=2)
        assert server.delayed.empty(), "Chassis requests continued during cooldown"
    print("PASS: a late chassis reply retires only its socket and backs off chassis requests")


def enet_yields_to_tuning(executable):
    with gateway(handler=SingleTesterGateway) as server, \
            worker(executable, None, ["--transport", "hsfz"]) as (frames, _):
        wait_for(frames, full_hsfz)
        env = {key: value for key, value in os.environ.items() if not key.startswith("ID6_FAKE_MOST")}
        result = subprocess.run([executable, "--mhd-maps", "--host", "127.0.0.1", "--port", "46801",
                                 "--map", "2"], capture_output=True, text=True, timeout=15, env=env)
        done = time.monotonic_ns() // 1_000_000
        assert result.stdout == "Accepted by DME: Map 2\n", result.stdout + result.stderr
        assert server.tuning.get_nowait() and server.tuning.empty(), "The tuning request shared the gateway"
        wait_for(frames, lambda frame: frame[0] > done and full_hsfz(frame), timeout=5)
    print("PASS: ENET telemetry gives the gateway to a tuning request and reconnects after it")


def automatic_priority(executable):
    with gateway() as server, worker(executable, "up") as (frames, _):
        wait_for(frames, dme_over_most, timeout=5)
        assert not server.seen, "Auto contacted Ethernet with healthy MOST"
    print("PASS: Auto uses verified MOST when both routes are available")


def forced_connections(executable):
    with gateway() as server, worker(executable, "up", ["--transport", "most"], delay_ms=60) as (frames, _):
        first = wait_for(frames, most_rpm, timeout=4)
        # Hold MOST beyond the normal 30-second HSFZ recovery probe.
        last = wait_for(frames, lambda f: f[0] >= first[0] + 31000, timeout=35)
        assert most_rpm(last) and not server.seen, "MOST only contacted the Ethernet gateway"
    with worker(executable, "up", ["--transport", "hsfz"]) as (frames, logs):
        time.sleep(4)  # Auto would have tried the available fake MOST by now.
        with gateway():
            wait_for(frames, full_hsfz, timeout=5)
        assert not any(b"FAKE-MOST bind" in line for line in list(logs.queue)), "ENET only opened MOST"
    print("PASS: forced MOST stays off Ethernet and forced ENET waits for its gateway")


def late_valid_scalar(executable):
    # A slow, valid response arrives inside the MOST transport timeout, but
    # later than the 1800 ms freshness limit for fast scalar readings.
    with worker(executable, "up", ["--transport", "most"], delay_ms=1850) as (frames, _):
        wait_for(frames, most_rpm, timeout=15)
    print("PASS: a valid slow MOST RPM reply is fresh when received")


def refused_tunnel_route(executable):
    with gateway(), worker(executable, "no-route-after-probe") as (frames, logs):
        wait_for(logs, lambda line: b"transport: MOST" in line)
        wait_for(frames, full_hsfz, timeout=6)
    print("PASS: repeated outer routing refusals retire MOST and restore Ethernet")


def main(executable):
    automatic_priority(executable)
    late_valid_scalar(executable)
    refused_tunnel_route(executable)
    forced_connections(executable)
    with worker(executable, "vehicle", ["--factory-tires"], struct.Struct("<4Q2I8H")) as (frames, _):
        wait_for(frames, lambda f: all(f[:4]) and f[4:]==(3,2,340,341,342,343,72,104,126,108))
    print("PASS: factory tire worker reads status, units and both wheel properties from the fake Vehicle service")

    chassis_timeout(executable)
    enet_yields_to_tuning(executable)

    with worker(executable, None) as (frames, logs):
        wait_for(logs, lambda line: b"FAKE-MOST bind unset" in line)
        with gateway():
            wait_for(frames, full_hsfz)
    print("PASS: failed MOST open allows HSFZ and tire readings to recover")

    with gateway(), worker(executable, "silent-after-probe") as (frames, logs):
        wait_for(logs, lambda line: b"transport: MOST" in line)
        wait_for(frames, full_hsfz, timeout=22)
        wait_for(logs, lambda line: b"verifying RPM" in line, timeout=36)
        began = time.monotonic_ns() // 1_000_000
        continuous_frames(frames, began, 1800, lambda f: not f[-1] & MOST_SOURCE and f[3] == 5000)
    print("PASS: a silent DME falls back to Ethernet and its next MOST probe preserves Ethernet readings")

    with gateway(), worker(executable, "drop", delay_ms=35) as (frames, logs):
        wait_for(logs, lambda line: b"transport: MOST" in line)
        wait_for(frames, full_hsfz)
        wait_for(frames, dme_over_most, timeout=45)
    print("PASS: tunnel loss falls back to HSFZ and a recovered tunnel retakes priority")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("collector", type=Path)
    main(parser.parse_args().collector.resolve())
