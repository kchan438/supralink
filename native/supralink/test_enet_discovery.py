"""Installer worker with synthetic identification replies and a loopback DME."""
import socket
import struct
import sys
import os
import subprocess
import tempfile
from pathlib import Path

from test_most_fallback import SwitchableGateway, gateway, worker, wait_for
from test_replay import ENET_OFFSET, FRAME, OVERVIEW_GROUP, EXCHANGE_OFFSET

generation = EXCHANGE_OFFSET + 8
packet = struct.Struct(f"<QQI{generation-20}xI{ENET_OFFSET-generation-4}x4BB1x")
assert packet.size == FRAME.size
default = "169.254.21.3"
live = "169.254.76.53"


def reply(ip=live, tag=b"DIAGADR10", kind=17):
    return socket.inet_aton(ip) + struct.pack(">IH", len(tag), kind) + tag


def failed(frame):
    return frame[2] & 512 and not frame[1]


def fresh(frame):
    return frame[1] & 2


class DropGroup(SwitchableGateway):
    def serve_connection(self):
        if getattr(self.server, "drop_next", False):
            self.server.drop_next = False
            return
        super().serve_connection()

    def response(self, target, req, mode):
        if target == 0x12 and req == "2f0101":
            self.server.writes += 1
            return None if self.server.drop_write else bytes.fromhex("6f0101")
        if getattr(self.server, "drop_group", False):
            if req == OVERVIEW_GROUP:
                self.server.drop_group = False
                return None
            # No usable chassis or scalar value before the group attempt.
            mode = "2"
        return super().response(target, req, mode)


def check(executable, temp, udp, server):
    udp.bind(("127.0.0.1", 0))
    udp.settimeout(3)
    env = dict(TEST_PORT=str(udp.getsockname()[1]), LIVE_IP=live, STALE_IP="")

    def run(mode="hsfz", fake=None, **changes):
        return worker(executable, fake, ["--transport", mode], packet, extra_env={**env, **changes})

    def identify(*answers):
        _, peer = udp.recvfrom(32)
        for answer in answers:
            udp.sendto(answer, peer)

    # The installer sees 192.168.8.1. The HU has a separate /20 and a
    # previously configured, stale address on its own diagnostic network.
    configured = Path(temp) / "configured"
    configured.write_text("10.30.17.8\n")
    with run(LOCAL_FILE=str(configured), VEHICLE="10.30.18.2/20", LIVE_IP="10.30.31.9") as (frames, logs):
        identify(reply("192.168.8.1"), reply("10.30.32.1"), reply("10.30.31.9"))
        status = wait_for(frames, lambda f: fresh(f) or failed(f), 3)
        assert status[4:] == (10, 30, 31, 9, 3), status
        assert configured.read_text() == "10.30.17.8\n"

    def search(options, answers, expected, queries=1):
        with subprocess.Popen([executable, "--search-gateway"], stdout=subprocess.PIPE,
                              env={**os.environ, **env, **options}) as child:
            for _ in range(queries):
                identify(*answers)
            out, _ = child.communicate(timeout=2)
            assert child.returncode == 0 and len(out) == 5, out
            if isinstance(expected, str):
                assert out == socket.inet_aton(expected) + bytes([3]), out
                return socket.inet_ntoa(out[:4])
            else:
                assert out[-1] == expected, out

    # A private alias is eligible on the ENET link. Collect both responses
    # in one window so even a late second gateway prevents a selection.
    alias = dict(ALIAS="172.19.50.3/23")
    search(alias, [reply("172.19.51.7"), reply("172.19.51.7")], "172.19.51.7", 2)
    with run(**alias, LIVE_IP="172.19.51.7", EXPECT_BIND="172.19.50.3") as (frames, logs):
        for _ in range(2):
            identify(reply("172.19.51.7"))
        assert wait_for(frames, fresh, 3)[4:] == (172, 19, 51, 7, 3)
    search(alias, [reply("172.19.51.7"), reply()], 4, 2)
    configured.write_text("192.168.10.134\n")
    private = dict(VEHICLE="192.168.10.130/26", LOCAL_FILE=str(configured))
    # finishSearch() passes the returned IP to the next collector. A menu
    # success alone is insufficient if that worker refuses the candidate.
    chosen = search(private, [reply("192.168.10.158")], "192.168.10.158")
    disconnect = Path(temp) / "disconnect"
    for mode in ("auto", "hsfz"):
        with worker(executable, None, ["--transport", mode, chosen], packet,
                    extra_env={**env, **private, "LIVE_IP": chosen, "EXPECT_BIND": "192.168.10.130",
                               "DISCONNECT": str(disconnect)}) as (frames, logs):
            assert wait_for(frames, fresh, 3)[4:] == (192, 168, 10, 158, 3)
            if mode == "hsfz":
                # When the interface disappears during a lease handoff the
                # temporary IP must not be reused over a different route.
                disconnect.touch()
                udp.sendto(b"\x01", ("127.0.0.1", 42861))
                assert wait_for(frames, failed, 3)[4:] == (192, 168, 10, 134, 1)
    assert configured.read_text() == "192.168.10.134\n"
    for invalid in ("192.168.10.128", "192.168.10.130", "192.168.10.191",
                    "192.168.8.1", "169.254.66.1", "8.8.8.8"):
        result = subprocess.run([executable, "--transport", "hsfz", invalid],
                                env={**os.environ, **env, **private}, capture_output=True, timeout=2)
        assert result.returncode == 2 and b"TCP " not in result.stderr, result
    search(private, [reply(f"192.168.10.{i}") for i in (127, 128, 130, 191, 192)] +
           [reply("192.168.10.140", tag=t) for t in
            (b"DIAGADR63", b"DIAGADR10DIAGADR63", b"DIAGADR101", b"badDIAGADR10")], 0)
    search(private, [reply("192.168.10.141"), reply("192.168.10.142")], 4)
    for pair in [(b"DIAGADR10", b"DIAGADR63"), (b"DIAGADR62", b"DIAGADR10")]:
        search(private, [reply("192.168.10.141", tag=t) for t in pair], 4)
    search(dict(MEDIA="tunnel"), [], 0, 0)
    search(dict(**private, SECOND="169.254.11.1/16", SECOND_MEDIA="tunnel"),
           [reply("192.168.10.158")], "192.168.10.158")
    search(dict(VEHICLE="10.30.18.2/20"), [], 0, 0)
    search(dict(**private, ALIAS="172.19.50.2/24"), [reply("192.168.10.150")], "192.168.10.150")
    search(dict(SECOND="172.19.50.4/23", **alias), [], 4, 0)
    search(dict(SECOND="169.254.1.8/16"), [], 4, 0)
    search(dict(VEHICLE="169.254.22.2/23"), [reply(), reply("169.254.23.1")], "169.254.23.1")

    # Separate one-shot process, with no access to telemetry's private candidate.
    suite = Path(temp) / "tuning-suite"
    suite.write_bytes(struct.pack("<I", 1))
    server.writes = 0
    server.drop_write = False
    lost = Path(temp) / "lost"
    with subprocess.Popen([executable, "--mhd-maps", "--map", "2"], cwd=temp,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                          env={**os.environ, **env, "DISCONNECT": str(lost)}) as action:
        _, peer = udp.recvfrom(32)
        lost.touch()
        udp.sendto(reply(), peer)
        out, err = action.communicate(timeout=5)
        assert "ENET and MOST unavailable" in out and server.writes == 0 and err.count("TCP ") == 1, (out, err)
    # No TCP connection and no discovery reply. Only the tunnel may see a write.
    with subprocess.Popen([executable, "--mhd-maps", "--map", "2"], cwd=temp,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                          env={**os.environ, **env, "ID6_FAKE_MOST": "up"}) as action:
        identify()
        out, err = action.communicate(timeout=5)
        assert out == "MOST\nAccepted by DME: Map 2\n", (out, err)
        assert "requests=1 writes=1" in err and server.writes == 0 and err.count("TCP ") == 1, err
    for answers, drop, expected, count in [
        ([reply(), reply("169.254.1.3")], False, "Multiple gateways", 0),
        ([reply()], False, "Accepted by DME: Map 2", 1),
        ([reply()], True, "unknown", 2),
    ]:
        server.drop_write = drop
        with subprocess.Popen([executable, "--mhd-maps", "--map", "2"], cwd=temp,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                              env={**os.environ, **env, "ID6_FAKE_MOST": "up",
                                   "EXPECT_BIND": "169.254.199.119"}) as action:
            identify(*answers)
            out, err = action.communicate(timeout=5)
            assert action.returncode == 0 and expected in out, (out, err)
            assert "FAKE-MOST bind" not in err, err
            assert server.writes == count and err.count("TCP ") == (1 if not count else 2), err

    with run() as (frames, logs):
        identify(reply("169.254.10.1", tag=b"DIAGADR63"), reply("169.254.11.1", kind=18), reply("10.1.2.3"),
                 reply("169.254.0.1"), reply("169.254.255.1"), reply("169.254.20.1", tag=b"DIAGADR101"),
                 reply("169.254.1.2")[:-1], reply(), reply())
        assert wait_for(frames, fresh, 3)[4:] == (169, 254, 76, 53, 3)
    # A peer may keep TCP open while rejecting every read. Recover from
    # the stale address, and do not mistake partial readings for an outage.
    server.phase.write_text("2")
    with run(STALE_IP=default) as (frames, logs):
        status = wait_for(frames, failed, 6)
        assert status[2] & 2048 and status[-1] == 2
        server.phase.write_text("oil-failed")
        identify(reply())
        first = wait_for(frames, fresh, 3)
        assert first[-1] == 3
        later = wait_for(frames, lambda f: failed(f) or (fresh(f) and f[0] >= first[0]+4000), 6)
        assert fresh(later) and later[3] == first[3]
    server.phase.write_text("0")
    server.drop_group = True
    with run() as (frames, logs):
        identify(reply())
        wait_for(logs, lambda line: line.startswith(b"TCP "+live.encode()), 2)
        wait_for(logs, lambda line: line.startswith(b"TCP "+live.encode()), 3)
        assert not server.drop_group
        recovered = wait_for(frames, lambda f: failed(f) or (fresh(f) and f[3] > 1), 2)
        assert fresh(recovered) and recovered[-1] == 3, "False outage during scalar fallback"
        # A healthy session followed by a lease handoff breaks the empty
        # streak. A single dropped reconnect must retain the discovered IP.
        server.drop_next = True
        udp.sendto(b"\x01", ("127.0.0.1", 42861))
        after = wait_for(frames, lambda f: failed(f) or (fresh(f) and f[3] > recovered[3]), 3)
        assert fresh(after) and after[-1] == 3 and not server.drop_next
    local, shared = Path(temp)/"local", Path(temp)/"shared"
    local.write_text(default+"\n")
    shared.write_text(live+"\n")
    with run("auto", LOCAL_FILE=str(local), SHARED_FILE=str(shared)) as (frames, logs):
        identify(reply(), reply("169.254.2.1"))
        assert wait_for(frames, failed, 3)[2] & 1024
        assert wait_for(frames, failed, 2)[2] & 1024
        assert local.read_text() == default+"\n"
    local.write_text("169.254.12.11\n")
    with run("auto", LOCAL_FILE=str(local), SHARED_FILE=str(shared)) as (frames, logs):
        identify(reply())
        assert wait_for(frames, fresh, 3)[4:] == (169, 254, 76, 53, 3)
        assert local.read_text() == "169.254.12.11\n"
    # A stale endpoint can accept TCP but produce no usable data.
    server.phase.write_text("disconnect")
    with run(LOCAL_FILE=str(local), LIVE_IP="169.254.12.11") as (frames, logs):
        identify(reply())
        assert wait_for(frames, lambda f: failed(f) and f[-1] == 3, 3)[4:8] == (169, 254, 76, 53)
    server.phase.write_text("0")
    with run(LOCAL_FILE=str(local), SHARED_FILE=str(shared)) as (frames, logs):
        identify()
        assert wait_for(frames, failed, 2)[4:] == (169, 254, 12, 11, 1)
        local.write_text("invalid\n")
        assert wait_for(frames, fresh, 3)[-1] == 1
    with run() as (frames, logs):
        identify(reply("169.254.13.8"))
        assert wait_for(frames, failed, 2)[4:] == (169, 254, 13, 8, 3)
        assert wait_for(frames, failed, 2)[-1] == 2
    server.phase.write_text("disconnect")
    with run() as (frames, logs):
        identify(reply())
        # Two TCP sessions without any data retire the discovered endpoint.
        for source in (3, 2):
            assert wait_for(frames, failed, 3)[-1] == source
    server.phase.write_text("0")
    # The menu's separate UDP-only worker reports a candidate, never a connection.
    for replies, source in [([reply()], 3), ([reply(), reply("169.254.9.1")], 4), ([], 0)]:
        with subprocess.Popen([executable, "--search-gateway"], stdout=subprocess.PIPE,
                              env={**os.environ, **env}) as search:
            identify(*replies)
            out, _ = search.communicate(timeout=2)
            assert search.returncode == 0 and len(out) == 5 and out[-1] == source
            if source == 3:
                assert out[:4] == socket.inet_aton(live)
    with worker(executable, None, ["--transport", "hsfz", live], packet, extra_env=env) as (frames, logs):
        assert wait_for(frames, fresh, 2)[-1] == 3
    with run(LIVE_IP=default) as (frames, logs):
        assert wait_for(frames, fresh, 2)[-1] == 2
    with run("auto", "up") as (frames, logs):
        assert wait_for(frames, fresh, 3)[2] & 256
    udp.settimeout(.15)
    try:
        udp.recvfrom(32)
        raise AssertionError("unexpected discovery")
    except socket.timeout:
        pass
    udp.settimeout(3)
    with run("auto") as (frames, logs):
        identify()
        assert wait_for(frames, failed, 2)[4:] == (169, 254, 21, 3, 2)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp, socket.socket(type=socket.SOCK_DGRAM) as udp, gateway(handler=DropGroup) as server:
        check(sys.argv[1], temp, udp, server)
    print("PASS: automatic and manual ENET discovery, stale and rejecting peers, partial data, "
          "group fallback, handoff, ambiguity, shared, MOST and offline fallback")
