"""Exercise the compiled collector over loopback HSFZ and its native output pipe."""
import argparse
from collections import Counter
import json
import math
import os
from pathlib import Path
import select
import struct
import subprocess
import sys
import tempfile
import threading
import time
from fixture import Gateway, Handler, payload, DME

# Keep these offsets in declaration order with struct snapshot in dashboard.h.
SCALARS = struct.Struct("<QQ8x43d")
IGNITION = struct.Struct("<QQ7d")
EXCHANGE = struct.Struct("<QII")
PUMP_RESULT = struct.Struct("<BBB16s")
IGNITION_OFFSET = SCALARS.size + 16  # brake_read and speed_read
EXCHANGE_OFFSET = IGNITION_OFFSET + IGNITION.size
PUMP_OFFSET = EXCHANGE_OFFSET + EXCHANGE.size
FRAME = struct.Struct(SCALARS.format + f"{PUMP_OFFSET - SCALARS.size + 6 * PUMP_RESULT.size + 6}x")


OVERVIEW_GROUP = "22420548074436"
OIL_GROUP = "2248074436"
RAIL_GROUP = "22565856c1"
CYLINDER_GROUP = "224a494a4a4a4c4a4d4a4e4a4f"
FAST = (1 << 0) | (1 << 1) | (1 << 18)


PUMP_REPLIES = {
    "2240e6": "6240e6" + bytes([0,0,255,0,0,0,0,0,0,0,0,0,0]).hex(),
    "225910": "62591000",
    "225593": "62559309c4",          # Fan request 25.00%.
}


class CoolingDME(Handler):
    def response(self, target, req, mode):
        if target == 0x12 and req in PUMP_REPLIES:
            self.server.pump_reads[req] += 1
            if req == self.server.timeout_did:
                time.sleep(1.5)  # Exceed the collector's HSFZ reply deadline.
            return bytes.fromhex(PUMP_REPLIES[req])
        return super().response(target, req, mode)


def pump_rows(packet):
    return [PUMP_RESULT.unpack_from(packet, PUMP_OFFSET + i * PUMP_RESULT.size)
            for i in range(6)]


def intake_fuel_most_replay(executable):
    fuel_bits = sum(1 << ch for ch in range(38, 43))
    env = dict(os.environ, ID6_FAKE_MOST="up", ID6_FAKE_MOST_DELAY_MS="30")
    with subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          bufsize=0, env=env) as child:
        try:
            child.stdin.write(bytes([2]))
            for packet in packets(child.stdout, timeout=12):
                flags, page = struct.unpack_from("<II", packet, 16)
                _, valid, *values = FRAME.unpack(packet)
                if page == 2 and flags & (1 << 8) and valid & fuel_bits == fuel_bits:
                    assert math.isclose(values[39],0x1387*.002*145.038)
                    assert math.isclose(values[40],0x158c*.002*145.038)
                    assert math.isclose(values[41],0x1364*.0145038)
                    assert values[42] == 48
                    print("PASS: pre-throttle air and all four fuel candidates decode over fake MOST")
                    return
            raise AssertionError("Intake & Fuel readings did not arrive on MOST")
        finally:
            child.terminate()
            child.wait(timeout=4)


def cooling_most_replay(executable):
    # This host DSI fixture answers coolant and refuses every pump DID.
    with subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0,
                          env=dict(os.environ, ID6_FAKE_MOST="up")) as child:
        try:
            child.stdin.write(bytes([1]))
            for packet in packets(child.stdout, timeout=18):
                flags, page = struct.unpack_from("<II", packet, 16)
                if page != 1 or not flags & (1 << 8):
                    continue
                rows = pump_rows(packet)
                if all(status for status, _, _, _ in rows[3:]):
                    assert [row[:3] for row in rows[3:]] == [(2, 0x31, 0)] * 3, rows
                    assert FRAME.unpack(packet)[1] & (1 << 8), "Missing coolant control"
                    break
        finally:
            child.terminate()
            child.wait(timeout=4)
    print("PASS: all three DME refusals reported on the MOST Cooling page")


def cooling_replay(executable, port=46801):
    with tempfile.TemporaryDirectory() as tmp, Gateway(("127.0.0.1", port), CoolingDME) as server:
        server.phase = Path(tmp) / "phase"
        server.phase.write_text("0")
        server.trace = Path(tmp) / "trace"
        server.seen = set()
        server.pump_reads = Counter()
        server.timeout_did = None
        threading.Thread(target=server.serve_forever, daemon=True).start()
        child = subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
        try:
            def on_page(page, timeout=10):
                for packet in packets(child.stdout, timeout):
                    if struct.unpack_from("<I", packet, 20)[0] == page:
                        yield packet

            child.stdin.write(bytes([1]))
            for sample in on_page(1):
                results = pump_rows(sample)
                if all(status for status, _, _, _ in results[3:]):
                    break
            assert server.pump_reads == Counter({req: 1 for req in PUMP_REPLIES}), server.pump_reads
            assert [row[:3] for row in results] == [(0,0,0)]*3 + [(1,0,13),(1,0,1),(1,0,2)]
            _, valid, *values = FRAME.unpack(sample)
            assert valid >> 34 == 0b1101
            assert values[34] == values[36] == 0 and values[37] == 25
            assert not any(row[0] for row in results[:3])

            child.stdin.write(bytes([2]))
            for sample in on_page(2):
                assert not any(status for status, _, _, _ in pump_rows(sample))
                switched = FRAME.unpack(sample)[0]
                initial = server.pump_reads.copy()
                break
            for sample in on_page(2):
                if FRAME.unpack(sample)[0] - switched >= 2200:
                    break
            assert server.pump_reads == initial, "Cooling requests continued on Intake"

            server.timeout_did = "2240e6"
            child.stdin.write(bytes([1]))
            for sample in on_page(1):
                results = pump_rows(sample)
                if results[3][0] == 5:
                    failed_link = EXCHANGE.unpack_from(sample, EXCHANGE_OFFSET)[1]
                    assert all(row[2] == 0 for row in results), results
                    break
            for sample in on_page(1, timeout=16):
                results = pump_rows(sample)
                if (EXCHANGE.unpack_from(sample, EXCHANGE_OFFSET)[1] != failed_link
                        and all(status for status, _, _, _ in results[3:])):
                    assert [row[:3] for row in results] == [
                        (0, 0, 0), (0, 0, 0), (0, 0, 0), (5, 0, 0), (1, 0, 1), (1, 0, 2)], results
                    break
            print("PASS: Cooling-only DME readout, valid idle zero, unavailable current and recovery past a timed-out DID")
        finally:
            child.terminate()
            child.wait(timeout=3)
            server.shutdown()


class GroupedDME(Handler):
    def response(self, target, req, mode):
        if target == 0x12 and req in (OVERVIEW_GROUP, OIL_GROUP):
            self.server.groups[req] += 1
            if req == OIL_GROUP:
                return bytes.fromhex("62 4807 2ee0 4436 1000")
            if self.server.release_probe is not None:
                self.server.release_probe.wait(timeout=2)
            if self.server.after_disconnect is not None:
                self.server.overview_reply = self.server.after_disconnect
                self.server.after_disconnect = None
                return None  # Close once. The next connection can serve the new values.
            return self.server.overview_reply
        if target == 0x12 and self.server.groups[OVERVIEW_GROUP]:
            # Distinguish fresh individual responses after a probe from the
            # initial fast readings already in the collector's snapshots.
            recovered = {"224205": "5000", "224807": "1800", "224436": "1801"}
            if req in recovered:
                return bytes.fromhex("62" + req[2:] + recovered[req])
        return super().response(target, req, mode)


def packets(stream, timeout=10):
    deadline=time.monotonic()+timeout
    while time.monotonic()<deadline:
        if select.select([stream],[],[],1)[0]:
            packet = stream.read(FRAME.size)
            if len(packet) != FRAME.size:
                raise AssertionError(f"Short worker frame ({len(packet)} bytes)")
            yield packet
    raise AssertionError("collector condition timed out")


def receive(stream, predicate, stale_wheels=0):
    for packet in packets(stream):
        _,valid,*values=FRAME.unpack(packet)
        recent=struct.unpack_from("<I",packet,16)[0]
        if not recent & stale_wheels and predicate(valid,values): return valid,values


class GMeterReplay(Handler):
    def response(self, target, req, mode):
        if target == 0x12 and req == OIL_GROUP:
            if self.server.disconnect:
                self.server.disconnect = False
                return None
            return self.server.oil_reply
        return super().response(target, req, mode)


def g_meter_replay(executable):
    rpm, pressure = 1 << 1, 1 << 18
    group = rpm | pressure
    def sample(page, generation, link, updated, valid):
        for packet in packets(child.stdout, 5):
            timestamp, bits, *values = FRAME.unpack(packet)
            current_page = struct.unpack_from("<I", packet, 20)[0]
            event = EXCHANGE.unpack_from(packet, EXCHANGE_OFFSET)
            if (current_page, event, bits) == (page, (updated, link, generation), valid):
                assert timestamp > 0
                return timestamp, values

    with tempfile.TemporaryDirectory() as tmp, Gateway(("127.0.0.1", 46801), GMeterReplay) as server:
        server.phase = Path(tmp) / "phase"
        server.phase.write_text("0")
        server.trace = Path(tmp) / "trace"
        server.seen = set()
        server.disconnect = False
        server.oil_reply = bytes.fromhex("62 4807 2db4 4436 10ce")
        threading.Thread(target=server.serve_forever, daemon=True).start()
        with subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as child:
            try:
                child.stdin.write(bytes([4]))
                sample(4, 1, 1, rpm, rpm)
                sample(4, 1, 1, pressure, group)
                t1, values = sample(4, 1, 1, group, group)
                assert values[1] == 5850 and round(values[18], 1) == 62.4
                t2, repeated = sample(4, 1, 1, group, group)
                assert t2 > t1 and repeated == values
                server.oil_reply = bytes.fromhex("62 4807 ffff 4436 0a43")
                _, values = sample(4, 1, 1, group, pressure)
                assert round(values[18], 1) == 38.1

                child.stdin.write(bytes([3, 4, 4]))
                sample(4, 4, 1, group, pressure)
                server.disconnect = True
                server.oil_reply = bytes.fromhex("7f 22 31")
                # First individual read on the new link cannot retain old pressure.
                sample(4, 4, 2, rpm, rpm)
                sample(4, 4, 2, pressure, group)
                sample(4, 4, 2, rpm, group)
                sample(4, 4, 2, pressure, group)
            finally:
                child.terminate()
                server.shutdown()
    print("PASS: G-meter reply times, paired and individual RPM/PSI, field loss, page visits and reconnect")


def grouped_replay(executable):
    valid_reply = bytes.fromhex("62 4205 6400 4807 3390 4436 0b00")
    grouped_boost = (0x6400 * 20 / 256000 - 1.013) * 14.5038

    def grouped_oil(bits, values):
        return (not bits & 1 and bits & (1 << 1) and values[1] == 6000
                and bits & (1 << 18) and math.isclose(values[18], 4096 * .0145038))

    def single_overview(bits, values):
        # The first two records carry distinguishable values even in a bad reply.
        # No part of a malformed group may appear in any published snapshot.
        assert not (bits & 1 and math.isclose(values[0], grouped_boost))
        assert not (bits & 2 and values[1] == 6600)
        return (bits & FAST == FAST and values[1] == 3072 and
                math.isclose(values[0], (1.6 - 1.013) * 14.5038) and
                math.isclose(values[18], 0x1801 * .0145038))

    cases = {
        "connection closed": None,
        "supported": valid_reply,
        "negative": bytes.fromhex("7f 22 31"),
        "truncated": valid_reply[:-1],
        "wrong final DID": valid_reply[:-4] + bytes.fromhex("4402 0b00"),
    }
    with tempfile.TemporaryDirectory() as tmp, Gateway(("127.0.0.1", 46801), GroupedDME) as server:
        server.phase = Path(tmp) / "phase"
        server.phase.write_text("0")
        server.trace = Path(tmp) / "trace"
        server.seen = set()
        threading.Thread(target=server.serve_forever, daemon=True).start()
        for case, reply in cases.items():
            server.overview_reply = reply
            server.after_disconnect = None
            server.release_probe = threading.Event() if case == "connection closed" else None
            server.groups = Counter()
            with subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0) as child:
                try:
                    if case == "supported":
                        receive(child.stdout, lambda bits, v: bits & FAST == FAST and
                                math.isclose(v[0], grouped_boost) and v[1] == 6600 and
                                math.isclose(v[18], 0x0b00 * .0145038))
                        # A supported group can have one unavailable sensor.
                        server.overview_reply = bytes.fromhex("62 4205 3200 4807 ffff 4436 0c00")
                        receive(child.stdout, lambda bits, v: (bits & FAST) == (FAST ^ 2) and
                                math.isclose(v[0], (1 - 1.013) * 14.5038) and
                                math.isclose(v[18], 0x0c00 * .0145038))
                        # A proven group survives an ordinary transport interruption.
                        server.after_disconnect = bytes.fromhex("62 4205 6400 4807 2580 4436 1234")
                        receive(child.stdout, lambda bits, v: bits & FAST == FAST and
                                v[1] == 4800 and math.isclose(v[18], 0x1234 * .0145038))
                    else:
                        if server.release_probe is not None:
                            # Keep the optional request silent until the UI has
                            # received all three fast individual starter readings.
                            receive(child.stdout, lambda bits, v: bits & FAST == FAST and
                                    v[1] == 5000 and math.isclose(v[18], 0x12da * .0145038))
                            server.release_probe.set()
                        receive(child.stdout, single_overview)
                    child.stdin.write(bytes([1]))
                    receive(child.stdout, grouped_oil)
                    if case != "supported":
                        child.stdin.write(bytes([0]))
                        receive(child.stdout, single_overview)
                        assert server.groups[OVERVIEW_GROUP] == 1, (case, server.groups)
                finally:
                    if server.release_probe is not None:
                        server.release_probe.set()
                    child.terminate()
        server.shutdown()
    print("PASS: grouped DME values, per-field validity, malformed replies and per-page fallback after reconnect")

def compare_reference(tree, values, phase, valid):
    sys.path.insert(0,str(tree.resolve()))
    from data_sources.obd_parser import parse_uds_response
    pids={p["id"]:p for p in json.loads((tree/"config/pids.json").read_text())["pids"]}
    for slot,name in ((0,"BOOST_PRESSURE"),(1,"RPM"),(5,"INTAKE_TEMP"),
                      (6,"AMBIENT_TEMP"),(7,"OIL_TEMP"),(8,"COOLANT_TEMP"),(9,"TRANSMISSION_TEMP"),
                      (18, 'OIL_PRESSURE'),
                      (19, 'RADIATOR_OUTLET_TEMP'),
                      (20, 'WATER_PUMP_TARGET'),
                      (21, 'WATER_PUMP_ACTUAL'),
                      (22, 'WATER_PUMP_CURRENT'),
                      (23, 'VEHICLE_SPEED'),
                      (24, 'INTAKE_MANIFOLD_PRESSURE'),
                      (25, 'IGN_FIRE_ANGLE_CYL_1'),
                      (26, 'IGN_FIRE_ANGLE_CYL_2'),
                      (27, 'IGN_FIRE_ANGLE_CYL_3'),
                      (28, 'IGN_FIRE_ANGLE_CYL_4'),
                      (29, 'IGN_FIRE_ANGLE_CYL_5'),
                      (30, 'IGN_FIRE_ANGLE_CYL_6'),
                      (31, 'IGN_OUTPUT_ANGLE'),
                      (32, 'IGN_ACTUAL_ANGLE'),
                      (33, 'IGN_TORQUE_TARGET_ANGLE')):
        if not valid & (1 << slot): continue
        p=pids[name]
        response=payload(0x12,(p["mode"]+p["pid"]).lower(),phase)
        expected=parse_uds_response(response,p["mode"],p["pid"],p["formula"])
        if p["unit"]=="\u00b0F": expected=(expected-32)/1.8
        assert math.isclose(values[slot],expected,abs_tol=1e-6),(name,values[slot],expected)

def main(executable, reference=None):
    with tempfile.TemporaryDirectory() as tmp, Gateway(("127.0.0.1",46801),Handler) as server:
        server.phase=Path(tmp)/"phase"
        def set_phase(value):
            pending=Path(tmp)/"phase.next"
            pending.write_text(str(value))
            pending.replace(server.phase)
        set_phase(0)
        server.trace=Path(tmp)/"trace"; server.seen=set()
        threading.Thread(target=server.serve_forever,daemon=True).start()
        child=subprocess.Popen([executable],stdin=subprocess.PIPE,stdout=subprocess.PIPE,bufsize=0)
        receiver=child.stdout
        try:
            expected=((1<<19)-1) & ~12
            _,v=receive(receiver,lambda bits,v: bits==expected)
            if reference: compare_reference(reference,v,0,expected)
            wanted=[((0x31fb*20/256000)-1.013)*14.5038,5000,0,0,4096*16/65535*14.7,30,19,96,88.86,79.5]
            for actual,n in zip(v,wanted): assert math.isclose(actual,n,abs_tol=.001),(actual,n)
            for i,slot in enumerate([3,0,1,2]):
                assert math.isclose(v[10+2*i],(2300+slot*50)*.0145037738)
                assert v[11+2*i]==25+slot
            set_phase(1)
            _,v=receive(receiver,lambda bits,v: bits==expected and v[1]==6600 and
                        v[6]==26 and v[11]==43 and v[17]==42 and v[4]<12.1)
            if reference: compare_reference(reference,v,1,expected)
            # Lose RL, then make its record collide with FR. FL and RR survive.
            for phase,missing in ((3,(14,15)),(4,(12,13,14,15))):
                set_phase(phase)
                wanted_bits=expected^sum(1<<i for i in missing)
                receive(receiver,lambda bits,v: bits==wanted_bits)
            set_phase(5)
            receive(receiver,lambda bits,v: bits==expected and v[15]==26,stale_wheels=1<<2)
            set_phase("partial-wheels")
            partial=expected & ~((1<<13)|(1<<14))
            receive(receiver,lambda bits,v: bits==partial and
                    math.isclose(v[12],2300*.0145037738) and v[15]==26)
            set_phase("no-wheels")
            receive(receiver,lambda bits,v: bits==expected & ~(((1 << 8)-1) << 10))
            set_phase("oil-failed")
            receive(receiver,lambda bits,v: bits==expected & ~(1 << 18) and v[1]==5000)
            set_phase("disconnect")
            # Wait until the fixture has actually closed one collector connection.
            deadline=time.monotonic()+8
            while not any(entry[0]=="disconnect" for entry in
                          map(json.loads,server.trace.read_text().splitlines())):
                assert time.monotonic()<deadline, "collector did not hit the scripted disconnect"
                time.sleep(.02)
            set_phase("oil-failed")
            for frame in packets(receiver):
                _,link,_=EXCHANGE.unpack_from(frame,EXCHANGE_OFFSET)
                _,bits,*values=FRAME.unpack(frame)
                if link>1 and bits & 2:
                    assert not bits & (1<<18) and values[1]==5000
                    break
            set_phase(1)
            receive(receiver,lambda bits,v: bits==expected and math.isclose(v[18],0xb00*.0145038))
            set_phase("parked")
            receive(receiver,lambda bits,v: bits==expected and
                    [v[i] for i in (11,13,15,17)]==[17,17,16,15],stale_wheels=15)
            set_phase(2)
            receive(receiver,lambda bits,v: bits==0)
            set_phase(0)
            # Every page must publish exactly its own dependencies. Return to
            # Overview to exercise wheel identity and cache re-acquisition.
            for page,indices in ((1,[1,7,18,8,19]),(2,[0,1,4,5,6,24,*range(38,43)]),
                                 (3,range(25,34)),(4,[1,18]),(0,[])):
                child.stdin.write(bytes([page]))
                mask=sum(1<<i for i in indices) if page else expected
                _,v=receive(receiver,lambda bits,v: bits==mask)
                if page==2:
                    assert math.isclose(v[38],0x34cb*.0234375-273.15)
                    assert math.isclose(v[39],0x1387*.002*145.038)
                    assert math.isclose(v[40],0x158c*.002*145.038)
                    assert math.isclose(v[41],0x1364*.0145038)
                    assert math.isclose(v[42],48)
                if reference: compare_reference(reference,v,0,mask)
            allowed={("0x12",r) for r in DME if r not in ("225545", "224306", "2258ea", "2258ed", "224ab1")}
            allowed.update(("0x29",r) for r in ("22f150","22dc98","22dc99","22dc9a","22dc9b"))
            actual={(addr,req) for _,addr,req,_ in map(json.loads,server.trace.read_text().splitlines())}
            # A short visit can end just after the first single readings,
            # before the optional grouped request.
            optional={("0x12",req) for req in (OVERVIEW_GROUP,OIL_GROUP,CYLINDER_GROUP,RAIL_GROUP,"2240e6","225910","225593")}
            assert actual-optional==allowed,(actual,allowed)
            print("PASS: page-specific requests, AFR, wheel assignments, parked readings and signal loss")
        finally:
            child.terminate(); child.wait(timeout=3); server.shutdown()
if __name__=="__main__":
    p=argparse.ArgumentParser(); p.add_argument("worker")
    p.add_argument("--supra-tree",type=Path)
    args=p.parse_args()
    intake_fuel_most_replay(args.worker)
    cooling_replay(args.worker)
    cooling_most_replay(args.worker)
    g_meter_replay(args.worker)
    grouped_replay(args.worker)
    main(args.worker,args.supra_tree)
