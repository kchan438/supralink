"""Run the collector's one-shot --mhd mode against the fake MOST DME.

No HSFZ gateway listens on the host port, so each run falls back to the MOST
tunnel exactly like a head unit without a configured gateway.
"""
import os
import struct
import subprocess
import sys

ACCEPTED, REFUSED, NO_REPLY, BUSY, NO_GATEWAY, ENGINE_OFF, INVALID = range(7)
CONTROLS = 9


def run(executable, control, fake="up"):
    env = dict(os.environ)
    env.pop("ID6_FAKE_MOST", None)
    if fake:
        env["ID6_FAKE_MOST"] = fake
    done = subprocess.run([executable, "--mhd", str(control)], stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, timeout=30)
    out = done.stdout
    assert len(out) == 8, (control, fake, out, done.stderr.decode(errors="replace"))
    magic, index, status, nrc = struct.unpack("<2sBBB3x", out)
    assert magic == b"MH", out
    return done.returncode, index, status, nrc


def main():
    executable = sys.argv[1]
    for control in range(CONTROLS):
        code, index, status, nrc = run(executable, control)
        assert (code, index, status, nrc) == (0, control, ACCEPTED, 0), (control, status, nrc)
    # An untuned DME refuses 2F: the press is reported, not assumed.
    assert run(executable, 2, "mhd-refuse") == (0, 2, REFUSED, 0x31)
    # Without the MOST library and without a gateway nothing can be sent.
    assert run(executable, 0, None)[2] == NO_GATEWAY
    code, index, status, _ = run(executable, CONTROLS)
    assert code == 2 and status == INVALID
    print("PASS: MHD map, Max Cooling and exhaust flap requests, refusal, no gateway, invalid control")


if __name__ == "__main__":
    main()
