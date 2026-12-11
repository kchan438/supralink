"""Build the SupraLink installer ZIP for macOS on Apple silicon and Intel.

Runs on macOS, Linux or Windows: Go cross-compiles both executables, and the
Go linker signs the Apple silicon one ad hoc, which macOS requires.
"""
from hashlib import sha256
from pathlib import Path
import argparse
import os
import re
import shutil
import struct
import subprocess
import tempfile
import time
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from dashboard_payload import read_dashboard_payload

# The ZIP folder of each executable matches `uname -m` on that Mac.
ARCHITECTURES = {'arm64': ('arm64', 0x0100000C), 'x86_64': ('amd64', 0x01000007)}
LC_CODE_SIGNATURE = 0x1D
LICENSES = ('Go.txt', 'ID6Apps.txt', 'NBT-AAD-LICENSE.md', 'NBT-AAD-NOTICE.txt',
            'golang-x-crypto.txt', 'golang-x-sys.txt')
LAUNCHER = 'Open SupraLink Installer.command'
EXECUTABLE = 'SupraLinkInstaller'


def release_tag(value):
    """A release number that is safe in file and folder names."""
    if len(value) > 32 or '..' in value or not re.fullmatch(r'v?[0-9][A-Za-z0-9.+-]*[A-Za-z0-9]|v?[0-9]', value):
        raise argparse.ArgumentTypeError('expected a release number such as v0.1.0-beta.7')
    return value


def check_macho(data, folder, embedded):
    machine = ARCHITECTURES[folder][1]
    if len(data) < 32:
        raise ValueError('macOS executable is truncated')
    magic, cputype, _, _, ncmds = struct.unpack_from('<IIIII', data, 0)
    if magic != 0xFEEDFACF or cputype != machine:
        raise ValueError(f'Incorrect macOS architecture in {folder}')
    commands, offset = set(), 32
    for _ in range(ncmds):
        command, size = struct.unpack_from('<II', data, offset)
        commands.add(command)
        offset += size
    if folder == 'arm64' and LC_CODE_SIGNATURE not in commands:
        raise ValueError('Apple silicon executable has no code signature')
    for name, contents in embedded.items():
        if contents not in data:
            raise ValueError(f'macOS executable is missing embedded {name}')


root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--payload', type=Path, default=root/'build/native/SupraLink')
parser.add_argument('--release', type=release_tag, help='Release number for the ZIP name and compatibility reports')
args = parser.parse_args()
out = root/'build'
out.mkdir(exist_ok=True)
payload = {f'SupraLink/{name}': data for name, data in read_dashboard_payload(args.payload).items()}
payload['tools/gaugedeck-fileops'] = (root/'installer/payload/tools/gaugedeck-fileops').read_bytes()
if not all(payload.values()):
    raise ValueError('Installer payload contains an empty file')
payload_manifest = ''.join(f'{sha256(data).hexdigest()}  {name}\n' for name, data in sorted(payload.items()))
build_id = args.release or 'local-' + sha256(payload_manifest.encode()).hexdigest()

files = {'README.md': (root/'macos/README.md').read_bytes(), LAUNCHER: (root/'macos'/LAUNCHER).read_bytes()}
for name in LICENSES:
    files[f'Licenses/{name}'] = (root/'windows/Licenses'/name).read_bytes()
executables = {LAUNCHER}
go = os.environ.get('GO', 'go')
env = dict(os.environ, CGO_ENABLED='0', GOPROXY='off', GOTOOLCHAIN='local', GOSUMDB='off', GOFLAGS='-mod=readonly')
with tempfile.TemporaryDirectory() as tmp:
    installer = Path(tmp)/'installer'
    shutil.copytree(root/'installer', installer, ignore=shutil.ignore_patterns('payload'))
    for name, data in payload.items():
        (installer/'payload'/name).parent.mkdir(parents=True, exist_ok=True)
        (installer/'payload'/name).write_bytes(data)
    subprocess.run([go, 'version'], check=True, env=env)
    test_env = dict(env, SUPRALINK_TEST_SOURCE_DIR=str(root/'installer'))
    test_env.pop('GOOS', None)
    test_env.pop('GOARCH', None)
    subprocess.run([go, 'test', '-v', '-count=1', './...'], cwd=installer, env=test_env, check=True)
    for folder, (arch, _) in ARCHITECTURES.items():
        exe = Path(tmp)/folder
        subprocess.run([go, 'build', '-buildvcs=false', '-trimpath', '-ldflags', f'-X main.dashboardRelease={build_id}', '-o', exe, '.'],
                       cwd=installer, env=dict(env, GOOS='darwin', GOARCH=arch), check=True)
        name = f'{folder}/{EXECUTABLE}'
        files[name] = exe.read_bytes()
        executables.add(name)
for name, data in payload.items():
    if name.startswith('SupraLink/'):
        files['payload/' + name] = data
files['SHA256SUMS.txt'] = ''.join(f'{sha256(data).hexdigest()}  {name}\n'
                                 for name, data in sorted(files.items())).encode()

stem = f'SupraLink-{args.release}-T24081I-Installer-macOS' if args.release else 'SupraLink-Installer-T24081I-macOS'
archive = out/(stem + '.zip')
prefix = stem + '/'
stamp = time.localtime()[:6]
with tempfile.TemporaryDirectory(dir=out) as tmp:
    staging = Path(tmp)/archive.name
    with ZipFile(staging, 'w', ZIP_DEFLATED) as z:
        for name, data in sorted(files.items()):
            info = ZipInfo(prefix + name, date_time=stamp)
            # Unix permissions survive extraction with Archive Utility, ditto and unzip.
            info.create_system = 3
            info.external_attr = (0o100755 if name in executables else 0o100644) << 16
            info.compress_type = ZIP_DEFLATED
            z.writestr(info, data)
    with ZipFile(staging) as z:
        if sorted(z.namelist()) != sorted(prefix + name for name in files):
            raise ValueError('Unexpected macOS installer ZIP entries')
        for info in z.infolist():
            name = info.filename[len(prefix):]
            if z.read(info) != files[name]:
                raise ValueError(f'macOS installer ZIP readback failed for {name}')
            if ((info.external_attr >> 16) & 0o111) != (0o111 if name in executables else 0):
                raise ValueError(f'Wrong permissions for {name}')
        for folder in ARCHITECTURES:
            check_macho(z.read(f'{prefix}{folder}/{EXECUTABLE}'), folder, payload)
            print(folder, 'Mach-O and byte-for-byte verification of', len(payload), 'embedded files passed.')
    archive_sha = sha256(staging.read_bytes()).hexdigest()
    staging.replace(archive)
for name in ['SupraLink/supralink-collector-qnx', 'SupraLink/libSupraLink.so']:
    print(sha256(payload[name]).hexdigest(), name)
print(archive_sha, archive.name)
