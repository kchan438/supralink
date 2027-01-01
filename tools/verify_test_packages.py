"""Compare both unversioned ZIPs with the same validated T24081I build."""
import argparse
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile

from dashboard_payload import read_dashboard_payload
from windows_payload import ARCHITECTURES, FILEOPS, LAUNCHER, check_exe

root = Path(__file__).resolve().parents[1]


def verify_portable(archive, payload):
    def component(name):
        path = "SupraLink/" + name
        if archive.namelist().count(path) != 1:
            raise ValueError(f"Missing or duplicate portable component: {name}")
        return archive.read(path)

    if component(LAUNCHER) != (root / "windows" / LAUNCHER).read_bytes():
        raise ValueError("Unexpected portable launcher")
    embedded = {**payload, FILEOPS: (root / "installer/payload" / FILEOPS).read_bytes()}
    for folder, _, machine in ARCHITECTURES:
        check_exe(component(f"{folder}/WebView2Loader.dll"), machine, {})
        check_exe(component(f"{folder}/SupraLinkInstaller.exe"), machine, embedded)


def verify_pair(dashboard, portable, payload):
    # The Windows importer's local-build marker is written by build-native.sh.
    hashes = " ".join(sha256(payload[name]).hexdigest()
                      for name in ("supralink-collector-qnx", "libSupraLink.so"))
    marker = f"<!-- SupraLink native SHA256 {hashes} -->".encode()
    manifest = payload["SupraLink.manifest"]
    if manifest.count(b"SupraLink native SHA256") != 1 or not manifest.rstrip().endswith(marker):
        raise ValueError("SupraLink.manifest must record the hashes of this native pair")

    expected = {"SupraLink/payload/SupraLink/" + name: data for name, data in payload.items()}
    for path, is_portable in ((dashboard, False), (portable, True)):
        with ZipFile(path) as archive:
            names = archive.namelist()
            if is_portable:
                names = [name for name in names if name.startswith("SupraLink/payload/")]
            if sorted(names) != sorted(expected):
                raise ValueError(f"Unexpected payload entries in {path.name}")
            for name, data in expected.items():
                if archive.read(name) != data:
                    raise ValueError(f"{path.name} has a different {name}")
            if is_portable:
                verify_portable(archive, payload)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local", action="store_true", help="Compare with a fresh local native build")
    args = parser.parse_args()
    build = root / "build"
    source = build / "native/SupraLink" if args.local else root / "installer/payload/SupraLink"
    verify_pair(build / "SupraLink-Dashboard.zip",
                build / "SupraLink-Installer-T24081I-Fullscreen-Windows.zip",
                read_dashboard_payload(source))
    print("Both ZIPs match the validated dashboard and its native SHA-256 pair.")
