"""Package a dashboard update for the installed SupraLink desktop app."""
import argparse
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--payload", type=Path, default=root / "build/native/BoostDeck")
args = parser.parse_args()
names = ("BoostDeck.manifest", "BoostDeck.xml", "BoostDeck_ALL_Images.zip",
         "boostdeck-collector-qnx", "libBoostDeck.so")
output = root / "build/SupraLink-Dashboard.zip"
output.parent.mkdir(exist_ok=True)
with TemporaryDirectory(dir=output.parent) as temp:
    staged = Path(temp) / output.name
    with ZipFile(staged, "w", compression=ZIP_DEFLATED) as archive:
        for name in names:
            data = (args.payload / name).read_bytes()
            if not data:
                raise ValueError(f"Empty dashboard file: {name}")
            archive.writestr("SupraLink/payload/BoostDeck/" + name, data)
    with ZipFile(staged) as archive:
        if archive.testzip() is not None:
            raise ValueError("Dashboard archive verification failed")
    staged.replace(output)
print(sha256(output.read_bytes()).hexdigest(), output.name)
