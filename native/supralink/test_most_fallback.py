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


class SwitchableGateway(Handler):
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


class TestGateway(Gateway):
    daemon_threads = False


@contextmanager
def gateway():
    with tempfile.TemporaryDirectory() as tmp, TestGateway(("127.0.0.1", 46801), SwitchableGateway) as server:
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
                frames.put(frame.unpack(packet))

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
            return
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
    required = 1 << 1 | 1 << 9
    return (valid & required == required and not valid & unavailable
            and values[1] == 2500 and values[9] == 87)


def main(executable):
    with worker(executable, "vehicle", ["--factory-tires"], struct.Struct("<4Q2I8H")) as (frames, _):
        wait_for(frames, lambda f: all(f[:4]) and f[4:]==(3,2,340,341,342,343,72,104,126,108))
    print("PASS: factory tire worker reads status, units and both wheel properties from the fake Vehicle service")

    with gateway() as server, worker(executable, "up") as (frames, _):
        wait_for(frames, dme_over_most)
        assert not server.seen, "Healthy MOST should not send HSFZ requests"
    print("PASS: healthy MOST wins when both transports are available")

    with worker(executable, None) as (frames, logs):
        wait_for(logs, lambda line: b"FAKE-MOST bind unset" in line)
        with gateway():
            wait_for(frames, full_hsfz)
    print("PASS: failed MOST open allows HSFZ and tire readings to recover")

    with gateway(), worker(executable, "silent-after-probe") as (frames, logs):
        wait_for(logs, lambda line: b"transport: MOST" in line)
        wait_for(frames, full_hsfz, timeout=22)
    print("PASS: a silent DME on an open MOST tunnel falls back to HSFZ")

    with gateway(), worker(executable, "drop", delay_ms=35) as (frames, logs):
        wait_for(logs, lambda line: b"transport: MOST" in line)
        wait_for(frames, full_hsfz)
        wait_for(frames, dme_over_most, timeout=45)
    print("PASS: tunnel loss falls back to HSFZ and a recovered tunnel retakes priority")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("collector", type=Path)
    main(parser.parse_args().collector.resolve())
