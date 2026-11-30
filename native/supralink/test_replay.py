"""Exercise the compiled collector over loopback HSFZ and its native output pipe."""
import argparse
import json
import math
from pathlib import Path
import select
import struct
import subprocess
import sys
import tempfile
import threading
import time
from fixture import Gateway, Handler, payload, DME

FRAME=struct.Struct("<QQ8x34d16x")

def receive(stream, predicate, stale_wheels=0):
    deadline=time.monotonic()+10
    while time.monotonic()<deadline:
        if not select.select([stream],[],[],2)[0]: continue
        packet=stream.read(FRAME.size)
        _,valid,*values=FRAME.unpack(packet)
        recent=struct.unpack_from("<I",packet,16)[0]
        if not recent & stale_wheels and predicate(valid,values): return valid,values
    raise AssertionError("collector condition timed out")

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
            set_phase("parked")
            receive(receiver,lambda bits,v: bits==expected and
                    [v[i] for i in (11,13,15,17)]==[17,17,16,15],stale_wheels=15)
            set_phase(2)
            receive(receiver,lambda bits,v: bits==0)
            set_phase(0)
            # Every page must publish exactly its own dependencies. Return to
            # Overview to exercise wheel identity and cache re-acquisition.
            for page,indices in ((1,[1,7,18]),(2,[8,19,20,21,22,23]),
                                 (3,[5,6,24]),(4,range(25,34)),(0,[])):
                child.stdin.write(bytes([page]))
                mask=sum(1<<i for i in indices) if page else expected
                _,v=receive(receiver,lambda bits,v: bits==mask)
                if reference: compare_reference(reference,v,0,mask)
            allowed={("0x12",r) for r in DME if r!="225545"}
            allowed.update(("0x29",r) for r in ("22f150","22dc98","22dc99","22dc9a","22dc9b"))
            actual={(addr,req) for _,addr,req,_ in map(json.loads,server.trace.read_text().splitlines())}
            assert actual==allowed,(actual,allowed)
            print("PASS: page-specific requests, AFR, wheel assignments, parked readings and signal loss")
        finally:
            child.terminate(); child.wait(timeout=3); server.shutdown()
if __name__=="__main__":
    p=argparse.ArgumentParser(); p.add_argument("worker")
    p.add_argument("--supra-tree",type=Path)
    args=p.parse_args(); main(args.worker,args.supra_tree)
