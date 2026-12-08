"""Package a dashboard update for the installed SupraLink desktop app."""
import argparse
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

from dashboard_payload import read_dashboard_payload, release_archive_stem, release_tag

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--payload", type=Path, default=root / "build/native/BoostDeck")
parser.add_argument("--release", type=release_tag, help="Release number for the ZIP and its top-level folder")
args = parser.parse_args()
payload = read_dashboard_payload(args.payload)
stem = release_archive_stem(args.release, "Dashboard") if args.release else "SupraLink-Dashboard"
prefix = stem if args.release else "SupraLink"
output = root / "build" / (stem + ".zip")
output.parent.mkdir(exist_ok=True)
with TemporaryDirectory(dir=output.parent) as temp:
    staged = Path(temp) / output.name
    with ZipFile(staged, "w", compression=ZIP_DEFLATED) as archive:
        for name, data in payload.items():
            archive.writestr(f"{prefix}/payload/BoostDeck/{name}", data)
    with ZipFile(staged) as archive:
        if archive.testzip() is not None:
            raise ValueError("Dashboard archive verification failed")
    staged.replace(output)
print(sha256(output.read_bytes()).hexdigest(), output.name)
