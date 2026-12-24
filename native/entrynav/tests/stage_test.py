import hashlib
import json
from pathlib import Path
import struct
import sys
import tarfile
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import resources
from stage import stage, PLUGIN, WORKER, ROOT


def fixture(kind, marker):
    data = bytearray(52)
    data[:7] = b"\x7fELF\x01\x01\x01"
    struct.pack_into("<HH", data, 16, kind, 40)
    struct.pack_into("<I", data, 36, 0x05000400)
    return data + marker


with TemporaryDirectory() as tmp:
    base = Path(tmp)
    folder = base / "payload"
    resources.generate(folder)
    (folder/PLUGIN).write_bytes(fixture(3, b"pluginAppInfo\0"))
    (folder/WORKER).write_bytes(fixture(2, b"/lib/ld-linux-armhf.so.3\0"))
    for lib in ("libAppFramework.A.so", "libCoreFramework.A.so"):
        (base/lib).write_bytes(fixture(3, lib.encode()))
    dest = base / "fixture.tar"
    stage(folder, base, dest)
    original = dest.read_bytes()
    stage(folder, base, dest)
    assert dest.read_bytes() == original
    with tarfile.open(dest) as archive:
        report = json.load(archive.extractfile("profile.json"))
        assert len(report["frameworks"]) == 2
        assert set(archive.getnames()) == set(report["files"]) | {"profile.json"}
        assert all("Framework" not in n for n in archive.getnames())
        for name, digest in report["files"].items():
            assert hashlib.sha256(archive.extractfile(name).read()).hexdigest() == digest
        assert archive.getmember("SupraLink/"+WORKER).mode == 0o755
    for name, src in ((PLUGIN, PLUGIN), (WORKER, "supralink-collector-qnx")):
        linux = (folder/name).read_bytes()
        (folder/name).write_bytes((ROOT/"installer/payload/SupraLink"/src).read_bytes())
        try:
            stage(folder, base, dest)
        except ValueError:
            pass
        else:
            raise AssertionError(f"accepted QNX {name}")
        (folder/name).write_bytes(linux)
print("PASS: deterministic bench archive, checksums, private library exclusion and QNX rejection")
