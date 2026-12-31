"""Compare both unversioned ZIPs with the same validated T24081I build."""
import argparse
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile

from dashboard_payload import read_dashboard_payload


def verify_pair(dashboard, portable, payload):
    # The Windows importer's local-build marker is written by build-native.sh.
    hashes = " ".join(sha256(payload[name]).hexdigest()
                      for name in ("supralink-collector-qnx", "libSupraLink.so"))
    marker = f"<!-- SupraLink native SHA256 {hashes} -->".encode()
    manifest = payload["SupraLink.manifest"]
    if manifest.count(b"SupraLink native SHA256") != 1 or not manifest.rstrip().endswith(marker):
        raise ValueError("SupraLink.manifest must record the hashes of this native pair")

    expected = {"SupraLink/payload/SupraLink/" + name: data for name, data in payload.items()}
    for path in (dashboard, portable):
        with ZipFile(path) as archive:
            names = archive.namelist()
            if path == portable:
                names = [name for name in names if name.startswith("SupraLink/payload/")]
            if sorted(names) != sorted(expected):
                raise ValueError(f"Unexpected payload entries in {path.name}")
            for name, data in expected.items():
                if archive.read(name) != data:
                    raise ValueError(f"{path.name} has a different {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local", action="store_true", help="Compare with a fresh local native build")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    build = root / "build"
    source = build / "native/SupraLink" if args.local else root / "installer/payload/SupraLink"
    verify_pair(build / "SupraLink-Dashboard.zip",
                build / "SupraLink-Installer-T24081I-Fullscreen-Windows.zip",
                read_dashboard_payload(source))
    print("Both ZIPs match the validated dashboard and its native SHA-256 pair.")
