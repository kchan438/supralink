"""Build SupraLink's NBTApps package and the record for the NBTApps catalogue.

The package is nbtapps/manifest.json with the version filled in, the five
dashboard files under payload/SupraLink and the hooks in nbtapps/scripts. It
is built and checked with NBTApps' own nbtpkg.py. That tool and the manifest
schema it reads are under the PolyForm Strict License, so this repo does not
carry them: they are fetched from tom-pryor/nbtapps at a pinned commit and
checked against their SHA-256 before they run. --nbtapps takes a local
checkout of that repo instead, as it is.

The output goes to build/nbtapps: <id>-<version>.nbtpkg and
nbtpkg-record.json, the two release assets the NBTApps catalogue's bot reads.
"""
import argparse
from datetime import datetime, timezone
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from urllib.request import urlopen

from dashboard_payload import read_dashboard_payload

PACKAGE_ID = "com.github.kchan438.supralink"
REPOSITORY = "https://github.com/kchan438/supralink"
NBTAPPS_COMMIT = "490bb969f50e066b9d7ce2a3fb216a631074b540"
NBTAPPS_FILES = {
    "headunit/tools/nbtpkg.py": "f5b91fc7cb70b85dfcc7ed1ae54dd0cb988d7d44fedecad7186ad815fc65987f",
    "headunit/spec/manifest.schema.json": "20e55da7aed1f7f10d4f7c690fae107acfc3fbf3ac6af3b0d1d4b03126362077",
}
VERSION = re.compile(r"^(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})\.(0|[1-9][0-9]{0,8})(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?$")

root = Path(__file__).resolve().parents[1]


def fetch_nbtpkg(folder):
    """Fetch nbtpkg.py and its schema into folder, laid out as in the NBTApps repo."""
    for name, digest in NBTAPPS_FILES.items():
        url = f"https://raw.githubusercontent.com/tom-pryor/nbtapps/{NBTAPPS_COMMIT}/{name}"
        with urlopen(url, timeout=60) as response:
            data = response.read(4 << 20)
        if sha256(data).hexdigest() != digest:
            raise SystemExit(f"{name} at {NBTAPPS_COMMIT} does not have the expected SHA-256")
        target = folder / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    return folder / "headunit/tools/nbtpkg.py"


def lf(data):
    return data.replace(b"\r\n", b"\n")


def stage(source, version, payload):
    manifest = json.loads((root / "nbtapps/manifest.json").read_text(encoding="utf-8"))
    if manifest["id"] != PACKAGE_ID:
        raise SystemExit(f"nbtapps/manifest.json must have the id {PACKAGE_ID}")
    manifest["version"] = version
    placed = {entry["src"] for entry in manifest["install"]["files"]}
    if placed != {"payload/SupraLink/" + name for name in payload}:
        raise SystemExit("nbtapps/manifest.json must place exactly the five dashboard files")
    source.mkdir()
    (source / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    for name, data in payload.items():
        target = source / "payload/SupraLink" / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    for hook in manifest["install"]["hooks"].values():
        target = source / hook["script"]
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(lf((root / "nbtapps" / hook["script"]).read_bytes()))


def nbtpkg(tool, *arguments):
    # -P keeps Python from importing modules from the tool's own folder. -I would
    # also hide the user's site packages, where `cryptography` often is.
    safe = ["-P"] if sys.version_info >= (3, 11) else []
    result = subprocess.run([sys.executable, *safe, str(tool), *map(str, arguments)], capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit(f"nbtpkg.py {arguments[0]} failed:\n{result.stdout}{result.stderr}")
    return result.stdout


def git_commit():
    result = subprocess.run(["git", "-C", str(root), "rev-parse", "HEAD"], capture_output=True, text=True)
    return result.stdout.strip() if result.returncode == 0 else ""


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--version", required=True, help="the package version, such as 0.2.0 or 0.2.0-beta.1")
    parser.add_argument("--payload", type=Path,
                        help="package a previously built native payload; default: run tools/build-native.sh")
    parser.add_argument("--key", type=Path, help="the author's private key (nbtpkg.py keygen); unsigned without it")
    parser.add_argument("--public-key", type=Path, help="the key to verify with; the .pub beside --key by default")
    parser.add_argument("--tag", help="the GitHub release that holds the package; v<version> by default")
    parser.add_argument("--commit", help="the commit the package is built from; git HEAD by default")
    parser.add_argument("--released", default=datetime.now(timezone.utc).strftime("%Y-%m-%d"))
    parser.add_argument("--note", action="append", default=[], help="one line of release notes; may be repeated")
    parser.add_argument("--nbtapps", type=Path, help="a local checkout of tom-pryor/nbtapps to use as it is")
    parser.add_argument("--output", type=Path, default=root / "build/nbtapps")
    args = parser.parse_args()

    if not VERSION.match(args.version):
        raise SystemExit(f"{args.version} is not a version NBTApps takes, such as 0.2.0 or 0.2.0-beta.1")
    commit = args.commit or git_commit()
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise SystemExit("Give the 40-character source commit with --commit")
    payload_dir = args.payload
    if payload_dir is None:
        subprocess.run(["bash", str(root / "tools/build-native.sh")], cwd=root, check=True)
        payload_dir = root / "build/native/SupraLink"
    payload = read_dashboard_payload(payload_dir)
    tag = args.tag or "v" + args.version
    archive = f"{PACKAGE_ID}-{args.version}.nbtpkg"

    args.output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as temp:
        temp = Path(temp)
        tool = args.nbtapps / "headunit/tools/nbtpkg.py" if args.nbtapps else fetch_nbtpkg(temp / "nbtapps")
        source = temp / "source"
        stage(source, args.version, payload)
        built = temp / "built"
        built.mkdir()
        nbtpkg(tool, "build", source, "-o", built, *(["--key", args.key] if args.key else []))
        package = built / archive
        if args.key:
            public = args.public_key or args.key.with_suffix(".pub")
            report = nbtpkg(tool, "verify", package, "--key", public)
        else:
            report = nbtpkg(tool, "verify", package, "--unsigned")
        shutil.copyfile(package, args.output / archive)

    data = (args.output / archive).read_bytes()
    record = {
        "id": PACKAGE_ID,
        "version": args.version,
        "record": {
            "url": f"{REPOSITORY}/releases/download/{tag}/{archive}",
            "sha256": sha256(data).hexdigest(),
            "released": args.released,
            "notes": args.note or [tag],
            "source": {"repo": REPOSITORY, "commit": commit},
        },
    }
    (args.output / "nbtpkg-record.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8",
                                                     newline="\n")
    print(report.strip())
    print(record["record"]["sha256"], archive, "signed" if args.key else "NOT signed")


if __name__ == "__main__":
    main()
