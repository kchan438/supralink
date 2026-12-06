from hashlib import sha256
from pathlib import Path
import os
import argparse
import re
import struct
import shutil
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

def check_collector(data):
    if (len(data) < 52 or data[:6] != b"\x7fELF\x01\x01" or
            struct.unpack_from("<HH", data, 16) != (2, 40)):
        raise ValueError("Expected a 32-bit little-endian ARM executable")
    required = (b"/usr/lib/ldqnx.so.2\0", b"libsocket.so.3\0",
                b"/var/opt/hmi/data/ID5/Plugins/BoostDeck/gateway-ip.txt\0",
                b"DSYSMOSTServer\0", b"transport: MOST", b"supralink\0",
                b"supralink-tires\0", b"--factory-tires\0")
    if any(s not in data for s in required) or b"ID6_FAKE_MOST" in data:
        raise ValueError("Expected the SupraLink vehicle collector with production MOST support")
    if b"SupraLink G-meter polling collector v3" not in data:
        raise ValueError("Rebuild the SupraLink native collector with G-meter polling before packaging")


def check_exe(data, machine, embedded):
    if data[:2] != b"MZ":
        raise ValueError("Windows executable header missing")
    pe = struct.unpack_from("<I", data, 60)[0]
    if data[pe:pe+4] != b"PE\0\0" or struct.unpack_from("<H", data, pe+4)[0] != machine:
        raise ValueError("Incorrect Windows architecture")
    for name, contents in embedded.items():
        if contents not in data:
            raise ValueError(f"Windows executable is missing embedded {name}")


root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--payload', type=Path, default=root/'build/native/BoostDeck')
parser.add_argument('--release', help='Release tag recorded in compatibility reports')
parser.add_argument('--setup', action='store_true', help='Build per-user setup with NSIS 3.11 or newer')
args = parser.parse_args()
if args.release and not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._/-]{0,127}', args.release):
    parser.error('--release must be a tag containing letters, digits, dots, underscores, slashes or hyphens')
out = root/'build'
out.mkdir(exist_ok=True)
expected = {'BoostDeck.manifest', 'BoostDeck.xml', 'BoostDeck_ALL_Images.zip',
            'boostdeck-collector-qnx', 'libBoostDeck.so'}
if not args.payload.is_dir() or {p.name for p in args.payload.iterdir()} != expected:
    raise ValueError(f'Expected the five native dashboard files in {args.payload}. Run tools/build-native.sh first.')
payload = {f'BoostDeck/{name}': (args.payload/name).read_bytes() for name in expected}
worker = payload['BoostDeck/boostdeck-collector-qnx']
dashboard = payload['BoostDeck/libBoostDeck.so']
check_collector(worker)
dashboard_symbols = (b'--factory-tires\0', b'driving.acceleratorPedal\0',
                     b'driving.brakeContact\0', b'driving.acceleration\0', b'screen_post_window',
                     b'WARMED UP %s\0', b'PSI\0', b'bar\0')
menu_labels = (b'SupraLink on full screen', b'Tire temperature', b'Tire pressure')
if (any(s not in dashboard for s in dashboard_symbols)
        or any(label not in payload['BoostDeck/BoostDeck.xml'] for label in menu_labels)):
    raise ValueError('Rebuild the native dashboard and its manual tire settings layout before packaging')
payload['tools/gaugedeck-fileops'] = (root/'installer/payload/tools/gaugedeck-fileops').read_bytes()
if not all(payload.values()):
    raise ValueError('Installer payload contains an empty file')
payload_manifest = ''.join(f'{sha256(data).hexdigest()}  {name}\n' for name, data in sorted(payload.items()))
build_id = args.release or 'local-' + sha256(payload_manifest.encode()).hexdigest()
files = {p.relative_to(root/'windows').as_posix():p.read_bytes() for p in (root/'windows').rglob('*')
         if p.is_file() and p.name not in {'LICENSE-EntryNav-Apps', 'setup.nsi'}}
go = os.environ.get('GO', 'go')
env = dict(os.environ, CGO_ENABLED='0', GOPROXY='off', GOTOOLCHAIN='local', GOSUMDB='off', GOFLAGS='-mod=readonly')
architectures = [('x64','amd64',0x8664), ('arm64','arm64',0xaa64)]
with tempfile.TemporaryDirectory() as tmp:
    installer = Path(tmp)/'installer'
    shutil.copytree(root/'installer', installer, ignore=shutil.ignore_patterns('payload'))
    for name, data in payload.items():
        (installer/'payload'/name).parent.mkdir(parents=True,exist_ok=True)
        (installer/'payload'/name).write_bytes(data)
    subprocess.run([go,'version'],check=True,env=env)
    test_env = dict(env, SUPRALINK_TEST_SOURCE_DIR=str(root/'installer'))
    test_env.pop('GOOS', None)
    test_env.pop('GOARCH', None)
    subprocess.run([go,'test','-v','-count=1','./...'],cwd=installer,env=test_env,check=True)
    webview = Path(subprocess.check_output([go, 'list', '-m', '-f', '{{.Dir}}', 'github.com/jchv/go-webview2'],
                                               cwd=installer, env=env, text=True).strip())
    for folder, arch, machine in architectures:
        loader = (webview/'webviewloader/sdk'/folder/'WebView2Loader.dll').read_bytes()
        check_exe(loader, machine, {})
        files[f'{folder}/WebView2Loader.dll'] = loader
        exe = Path(tmp)/(folder+'.exe')
        subprocess.run([go,'build','-buildvcs=false','-trimpath','-ldflags',f'-H windowsgui -X main.dashboardRelease={build_id}','-o',exe,'.'],cwd=installer,env=dict(env,GOOS='windows',GOARCH=arch),check=True)
        name = f'{folder}/SupraLinkInstaller.exe'
        files[name] = exe.read_bytes()
# The desktop app stages these files directly when preparing a release offline.
for name, data in payload.items():
    if name.startswith('BoostDeck/'):
        files['payload/' + name] = data
files['SHA256SUMS.txt'] = ''.join(f'{sha256(data).hexdigest()}  {name}\n'
                                 for name, data in sorted(files.items())).encode()
archive = out/'SupraLink-Installer-T24081I-Fullscreen-Windows.zip'
prefix = 'SupraLink/'
with tempfile.TemporaryDirectory(dir=out) as tmp:
    staging = Path(tmp)/archive.name
    with ZipFile(staging,'w',ZIP_DEFLATED) as z:
        for name,data in sorted(files.items()):
            z.writestr(prefix+name,data)
    with ZipFile(staging) as z:
        if sorted(z.namelist()) != sorted(prefix+name for name in files):
            raise ValueError('Unexpected Windows installer ZIP entries')
        for name,data in files.items():
            if z.read(prefix+name) != data:
                raise ValueError(f'Windows installer ZIP readback failed for {name}')
        for folder,_,machine in architectures:
            exe = z.read(prefix+folder+'/SupraLinkInstaller.exe')
            check_exe(exe,machine,payload)
            print(folder, 'PE and byte-for-byte verification of', len(payload), 'embedded files passed.')
    archive_sha = sha256(staging.read_bytes()).hexdigest()
    staging.replace(archive)
for name in ['BoostDeck/boostdeck-collector-qnx','BoostDeck/libBoostDeck.so']:
    print(sha256(payload[name]).hexdigest(),name)
print(archive_sha,archive.name)


if args.setup:
    setup_name = 'SupraLink-Setup-Windows.exe'
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        staging = Path(tmp)
        for name, contents in files.items():
            if name.startswith(('x64/', 'arm64/', 'Licenses/')):
                target = staging / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(contents)
        define = '/D' if os.name == 'nt' else '-D'
        subprocess.run([os.environ.get('MAKENSIS', 'makensis'), f'{define}STAGING={staging}',
                        f'{define}OUTPUT={staging/setup_name}', f'{define}VERSION={build_id}',
                        str(root/'windows/setup.nsi')], check=True)
        (staging/setup_name).replace(out/setup_name)
    print(sha256((out/setup_name).read_bytes()).hexdigest(), setup_name)
