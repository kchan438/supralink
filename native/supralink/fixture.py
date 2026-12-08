"""Loopback-only synthetic ECU for the native dashboard acceptance test."""
import argparse
import json
import socketserver
import struct
import time
from pathlib import Path

# Alternate fixture values deliberately use different temperatures and permuted wheel records.
DME = {"224205":("31fb","6400"),"224807":("2710","3390"),"225545":("0000","0fa0"),"225889":("1000","0d00"),
       "22580f":("68","80"),"225512":("76","84"),"224402":("00c0","00dc"),
       "224300":("0e24","0e6a"),"224650":("aa","c4")}

DME.update({
    "224436": ("12da", "0b00"),
    "225890": ("af", "c1"),
    "224306": ("a0", "b7"),
    "2258ea": ("9c", "ac"),
    "2258ed": ("14", "26"),
    "224ab1": ("2d43", "0850"),
    "224a2d": ("6380", "2b28"),
    "224a49": ("0066", "ffe8"),
    "224a4a": ("0068", "fff5"),
    "224a4c": ("006a", "0002"),
    "224a4d": ("006c", "000f"),
    "224a4e": ("006e", "001c"),
    "224a4f": ("0070", "0029"),
    "225624": ("0f", "fc"),
    "2259fa": ("0e", "06"),
    "2259fd": ("10", "04"),
    "2259d4": ("34cb", "36a0"),  # synthetic pre-throttle temperature
    "225658": ("1387", "2800"),
    "2256c1": ("158c", "2900"),
    "225463": ("1364", "1125"),
    "224ad5": ("80", "8a"),
})

def payload(target, req, phase):
    if phase==2: return bytes.fromhex("7f"+req[:2]+"31")
    if phase in (3,4,5):
        if target==0x29 and req=="22dc99":
            if phase==3: return bytes.fromhex("7f2231")
            answer=bytearray(payload(target,req,0))
            if phase==4: answer[3+4]=0xb1
            if phase==5: answer[3+17]=1
            return bytes(answer)
        return payload(target,req,0)
    if target==0x12 and req=="22565856c1":
        return b"\x62"+payload(target,"225658",phase)[1:]+payload(target,"2256c1",phase)[1:]
    if target==0x12 and req in DME:
        prefix=("41" if req.startswith("01") else "62")+req[2:]
        return bytes.fromhex(prefix+DME[req][phase])
    if target==0x29:
        if req=="22f150": return bytes.fromhex("62f1500f2510")
        if req=="22dbf5": return bytes.fromhex("62dbf5"+("0000","0fa0")[phase]+"00"*6)
        if req in ("22dc98","22dc99","22dc9a","22dc9b"):
            i=int(req[-2:],16)-0x98
            data=bytearray(24); data[4]=(0xb1,0xa2,0x83,0xc0)[i]
            data[5:7]=(2300+50*i+100*phase).to_bytes(2,"big")
            data[7]=75+i+15*phase
            data[10:12]=(int(time.monotonic()/3)%65536).to_bytes(2,"big")
            return bytes.fromhex("62"+req[2:])+data
    return bytes.fromhex("7f"+req[:2]+"31")

def drive_payload(target,req,now):
    # Nine seconds accelerating, one second above the shift point, then upshift.
    progress=min((now%10)/9,1.0)
    if (target,req) in ((0x12,"225545"),(0x29,"22dbf5")):
        travel=progress if target==0x12 else max(0,1-4*progress)
        return bytes.fromhex("62"+req[2:])+round(4000*travel).to_bytes(2,"big")+(bytes(6) if target==0x29 else b"")
    if target==0x12 and req in ("224807","224205"):
        raw=round((4250+2450*progress)*2) if req=="224807" else round(0x31fb+(0x6400-0x31fb)*progress)
        return bytes.fromhex("62"+req[2:])+raw.to_bytes(2,"big")
    return payload(target,req,int(progress>=0.65))

def color_payload(target,req,limits=False):
    """Synthetic display checks. Wheel DIDs arrive in FR, RL, RR, FL order."""
    if target==0x29 and req in ("22dc98","22dc99","22dc9a","22dc9b"):
        i=int(req[-2:],16)-0x98
        answer=bytearray(payload(target,req,0))
        psi=(35.3,35.6,35.9,35.0)[i]
        answer[8:10]=round(psi/0.0145037738).to_bytes(2,"big")
        answer[10]=(60,50,70,45)[i]+50
        return bytes(answer)
    if target==0x12:
        # Use the normal request and encoding for each synthetic sensor.
        values={"224205":"639c","224807":"2eb2","225545":"03e8","22580f":"96",
                "225512":"7c","224402":"008c" if limits else "00cc",
                "224300":"0e55","224650":"e8" if limits else "b5"}
        if req in values:
            return bytes.fromhex(("41" if req=="0149" else "62")+req[2:]+values[req])
    return payload(target,req,1)

def parked_payload(target,req,mode):
    if target==0x29 and req=="22dbf5":
        if mode=="parked-no-brake": return bytes.fromhex("7f2231")
        raw={"parked":0,"parked-half":1600,"parked-press":3200}[mode]
        return bytes.fromhex("62dbf5")+raw.to_bytes(2,"big")+bytes(6)
    if target==0x12 and req=="224ab1": return bytes.fromhex("624ab10000")
    if target==0x29 and req in ("22dc98","22dc99","22dc9a","22dc9b"):
        reply=bytearray(payload(target,req,0))
        corner=reply[7]&15
        reply[8:10]=round((34.4,35.2,34.8,34.8)[corner]/.0145037738).to_bytes(2,"big")
        reply[10]=(17,17,16,15)[corner]+50
        reply[13:15]=bytes(2)
        reply[20]=1
        return bytes(reply)
    return payload(target,req,0)

class Handler(socketserver.StreamRequestHandler):
    def response(self, target, req, mode):
        if mode=="disconnect":
            return None
        if mode=="oil-failed":
            return payload(target,req,2 if target==0x12 and req=="224436" else 0)
        if mode=="no-wheels":
            missing=target==0x29 and req in ("22dc98","22dc99","22dc9a","22dc9b")
            return payload(target,req,2 if missing else 0)
        if mode=="partial-wheels":
            response=bytearray(payload(target,req,0))
            if target==0x29 and req=="22dc98":  # FR pressure only
                response[3+7]=0xff
            elif target==0x29 and req=="22dc99":  # RL temperature only
                response[3+5:3+7]=b"\xff\xff"
            return bytes(response)
        if mode=="tire-profiles" and target==0x29 and req in ("22dc98","22dc99","22dc9a","22dc9b"):
            sample=bytearray(color_payload(target,req))
            # FL, FR, RL, RR all cross a threshold on the 4 S -> RE-71RZ change.
            sample[10]=50+(32,50,59,65)[sample[7]&15]
            return bytes(sample)
        if mode in ("tire-profiles","colors","limits"):
            return color_payload(target,req,limits=mode=="limits")
        if mode in ("parked","parked-half","parked-press","parked-no-brake"):
            return parked_payload(target,req,mode)
        if mode=="drive":
            return drive_payload(target,req,time.monotonic())
        return payload(target,req,int(mode))

    def handle(self):
        try:
            self.serve_connection()
        except (BrokenPipeError, ConnectionResetError):
            pass  # Stopping the worker can close its socket during a reply.

    def serve_connection(self):
        while True:
            hdr=self.rfile.read(6)
            if len(hdr)!=6: return
            n,kind=struct.unpack(">IH",hdr)
            if kind!=1 or n not in (4,5,7,9): return
            b=self.rfile.read(n)
            if len(b)!=n or b[0]!=0xf4: return
            mode=self.server.phase.read_text().strip()
            req=b[2:].hex()
            answer=self.response(b[1],req,mode)
            phase=int(mode) if mode.isdigit() else mode
            key=(phase,b[1],req)
            if key not in self.server.seen:
                self.server.seen.add(key)
                with self.server.trace.open("a") as f:
                    print(json.dumps([phase,hex(b[1]),req,answer.hex() if answer is not None else None]),file=f)
            if answer is None: return
            body=bytes((b[1],b[0]))+answer
            self.wfile.write(struct.pack(">IH",len(body),1)+body)
class Gateway(socketserver.ThreadingTCPServer):
    allow_reuse_address=True
    daemon_threads=True

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--port",type=int,default=46812)
    p.add_argument("--phase",type=Path,required=True); p.add_argument("--trace",type=Path,required=True)
    args=p.parse_args()
    with Gateway(("127.0.0.1",args.port),Handler) as gateway:
        gateway.phase=args.phase; gateway.trace=args.trace; gateway.seen=set()
        gateway.serve_forever()
