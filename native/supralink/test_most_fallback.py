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
        if target == 0x12 and self.server.dme_delay:
            self.server.delayed.put(time.monotonic_ns() // 1_000_000)
            self.server.finished.wait(self.server.dme_delay)
            return None
        if target == 0x29 and req == "22dc98" and self.server.chassis_delay:
            self.server.delayed.put(time.monotonic_ns() // 1_000_000)
            self.server.finished.wait(self.server.chassis_delay)
        return super().response(target, req, mode)

    def serve_connection(self):
        if self.server.probe_mode:
            # The worker is already on MOST. Its first HSFZ message must be
            # the RPM probe. Simulate a usable reading followed by a FIN or
            # an ordinary HSFZ acknowledgement queued behind the reading.
            rpm_request = bytes.fromhex("00 00 00 05 00 01 f4 12 22 48 07")
            if self.rfile.read(len(rpm_request)) != rpm_request:
                return
            rpm_reply = bytes.fromhex("00 00 00 07 00 01 12 f4 62 48 07 27 10")
            if self.server.probe_mode == "closed":
                self.wfile.write(rpm_reply)
                self.request.shutdown(socket.SHUT_WR)
                self.server.delayed.put(time.monotonic_ns() // 1_000_000)
                return
            ack = bytes.fromhex("00 00 00 02 00 02 f4 12")
            self.wfile.write(rpm_reply + ack)
        super().serve_connection()

    def handle(self):
        with self.server.lock:
            if self.server.finished.is_set():
                return
            self.server.clients.add(self.request)
        try:
            if self.server.silent:
                self.server.finished.wait(15)
            else:
                super().handle()
        except (ConnectionResetError, BrokenPipeError):
            pass
        finally:
            with self.server.lock:
                self.server.clients.discard(self.request)


class TestGateway(Gateway):
    daemon_threads = False


@contextmanager
def gateway(silent=False, *, dme_delay=0, chassis_delay=0, probe_mode=""):
    with tempfile.TemporaryDirectory() as tmp, TestGateway(("127.0.0.1", 46801), SwitchableGateway) as server:
        server.silent = silent
        server.probe_mode = probe_mode
        server.dme_delay = dme_delay
        server.chassis_delay = chassis_delay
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


def failed_recovery(executable):
    with worker(executable, "up", delay_ms=50) as (frames, _):
        wait_for(frames, dme_over_most)
        # The gateway can answer DSC identity requests, but DME never answers.
        with gateway(dme_delay=1.2) as server:
            began = server.delayed.get(timeout=40)
            continuous_frames(frames, began, 1000, most_rpm)
    print("PASS: a DSC-only recovery candidate leaves working MOST telemetry uninterrupted")


def chassis_timeout(executable):
    with gateway(chassis_delay=.45) as server, worker(executable, "up") as (frames, _):
        began = server.delayed.get(timeout=5)
        # RPM is briefly unavailable in the first snapshot of a new socket.
        # Every test-window snapshot must still be from HSFZ.
        def hsfz(frame):
            return not frame[-1] & MOST_SOURCE and (not frame[1] & RPM or frame[3] == 5000)

        continuous_frames(frames, began, 2000, hsfz)
        wait_for(frames, lambda frame: frame[1] & RPM and frame[3] == 5000, timeout=2)
        assert server.delayed.empty(), "Chassis requests continued during cooldown"
    print("PASS: a late chassis reply retires only its socket and backs off chassis requests")


def main(executable):
    with worker(executable, "vehicle", ["--factory-tires"], struct.Struct("<4Q2I8H")) as (frames, _):
        wait_for(frames, lambda f: all(f[:4]) and f[4:]==(3,2,340,341,342,343,72,104,126,108))
    print("PASS: factory tire worker reads status, units and both wheel properties from the fake Vehicle service")

    # Both 30 s probes fit in the fake service's request history.
    with worker(executable, "up", delay_ms=80) as (frames, _):
        wait_for(frames, dme_over_most)
        with gateway(probe_mode="closed") as server:
            began = server.delayed.get(timeout=40)
            continuous_frames(frames, began, 1000, most_rpm)
            server.probe_mode = "queued acknowledgement"
            wait_for(frames, full_hsfz, timeout=45)
    print("PASS: MOST survives a closed candidate and hands over with queued HSFZ traffic intact")

    failed_recovery(executable)
    chassis_timeout(executable)

    for silent in (False, True):
        with worker(executable, "up") as (frames, _):
            with gateway():
                wait_for(frames, full_hsfz)
            if silent:
                with gateway(silent=True):
                    wait_for(frames, dme_over_most)
            else:
                wait_for(frames, dme_over_most)
        print("PASS: established HSFZ fails over with", "TCP accepting but silent" if silent else "port closed")

    with worker(executable, None) as (frames, logs):
        wait_for(logs, lambda line: b"FAKE-MOST bind unset" in line)
        with gateway():
            wait_for(frames, full_hsfz)
    print("PASS: failed MOST open allows HSFZ and tire readings to recover")

    lost = subprocess.run([executable], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                          stderr=subprocess.PIPE, env=dict(os.environ, ID6_FAKE_MOST="drop"),
                          timeout=15)
    assert lost.returncode == 1 and b"transport: MOST" in lost.stderr, lost.stderr
    with gateway(), worker(executable, "drop") as (frames, _):
        wait_for(frames, full_hsfz)
    print("PASS: a lost MOST tunnel exits and the next worker starts on HSFZ")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("collector", type=Path)
    main(parser.parse_args().collector.resolve())
