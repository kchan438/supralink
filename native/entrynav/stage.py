"""Create a reproducible bench archive for one ARM Linux framework pair."""
import hashlib
import io
import json
from pathlib import Path
import struct
import sys
import tarfile
from xml.etree import ElementTree as ET
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
PLUGIN = "libSupraLink.so"
WORKER = "supralink-collector"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def verify_arm(data, name):
    if len(data) < 52 or data[:7] != b"\x7fELF\x01\x01\x01":
        raise ValueError(f"{name} requires 32-bit little-endian ELF")
    kind, machine = struct.unpack_from("<HH", data, 16)
    flags, = struct.unpack_from("<I", data, 36)
    if machine != 40 or kind not in ((2, 3) if name == WORKER else (3,)):
        raise ValueError(f"Wrong machine or ELF type for {name}")
    if flags & 0xFF000600 != 0x05000400:
        raise ValueError(f"{name} requires ARM EABI5 hard float")
    if name == WORKER and b"/lib/ld-linux-armhf.so.3\0" not in data:
        raise ValueError("Unexpected worker interpreter")
    if name == PLUGIN and b"pluginAppInfo\0" not in data:
        raise ValueError("Missing plugin descriptor")


def stage(folder, libraries, dest):
    files = {}
    for name in (PLUGIN, WORKER, "SupraLink.xml", "SupraLink.manifest", "SupraLink_ALL_Images.zip"):
        files["SupraLink/"+name] = (folder/name).read_bytes()
    for name in (PLUGIN, WORKER):
        verify_arm(files["SupraLink/"+name], name)
    manifest = ET.fromstring(files["SupraLink/SupraLink.manifest"])
    if (manifest.findtext("name") != "SupraLink" or manifest.findtext(".//pluginAppConnector/id") != "130"
            or manifest.find(".//WidgetDBFile") is not None):
        raise ValueError("Unexpected EntryNav2 manifest")
    layout = ET.fromstring(files["SupraLink/SupraLink.xml"])
    if {m.get("id") for m in layout.iter("raDataModel")} != {str(i) for i in range(50, 59)}:
        raise ValueError("Unexpected EntryNav2 models")
    with ZipFile(io.BytesIO(files["SupraLink/SupraLink_ALL_Images.zip"])) as archive:
        if archive.namelist() != ["58150.png"] or archive.testzip():
            raise ValueError("Unexpected EntryNav2 images")
    frameworks = {}
    for name in ("libAppFramework.A.so", "libCoreFramework.A.so"):
        data = (libraries/name).read_bytes()
        verify_arm(data, name)
        frameworks[name] = sha(data)
    for name in ("LICENSE", "licenses/idrive7-apps-LICENSE"):
        files[name] = (ROOT/name).read_bytes()
    profile = {"target": "entrynav2-linux-armhf", "display": "1280x480", "validation": "bench-only",
               "frameworks": frameworks, "files": {name: sha(data) for name, data in files.items()}}
    files["profile.json"] = (json.dumps(profile, indent=2, sort_keys=True)+"\n").encode()
    with tarfile.open(dest, "w", format=tarfile.USTAR_FORMAT) as archive:
        for name, data in sorted(files.items()):
            info = tarfile.TarInfo(name)
            info.size = len(data)
            info.mode = 0o755 if name == "SupraLink/"+WORKER else 0o644
            archive.addfile(info, io.BytesIO(data))


if __name__ == "__main__":
    stage(*(Path(arg) for arg in sys.argv[1:]))
