from hashlib import sha256
from pathlib import Path
import os
import argparse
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
                b"DSYSMOSTServer\0", b"transport: MOST", b"supralink\0")
    if any(s not in data for s in required) or b"ID6_FAKE_MOST" in data:
        raise ValueError("Expected the SupraLink vehicle collector with production MOST support")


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
parser.add_argument('--payload', type=Path, default=root/'installer/payload/BoostDeck')
args = parser.parse_args()
out = root/'build'
out.mkdir(exist_ok=True)
payload = {f'BoostDeck/{p.name}': p.read_bytes() for p in args.payload.iterdir() if p.is_file()}
assert len(payload) == 5
worker = payload['BoostDeck/boostdeck-collector-qnx']
dashboard = payload['BoostDeck/libBoostDeck.so']
check_collector(worker)
assert all(s in worker for s in [b'supralink-tires\0', b'--factory-tires\0'])
assert all(s in dashboard for s in [b'--factory-tires\0',b'driving.acceleratorPedal\0',b'driving.brakeContact\0'])
if (b'screen_post_window' not in dashboard or b'SupraLink on full screen' not in payload['BoostDeck/BoostDeck.xml']
        or b'SupraLink page-scoped collector v1' not in worker):
    raise ValueError('Rebuild the SupraLink native dashboard, page-scoped collector and layout before packaging')
payload['tools/gaugedeck-fileops'] = (root/'installer/payload/tools/gaugedeck-fileops').read_bytes()
files = {p.relative_to(root/'windows').as_posix():p.read_bytes() for p in (root/'windows').rglob('*')
         if p.is_file() and p.name != 'LICENSE-EntryNav-Apps'}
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
    tests = '^(TestSupraLink(Package|DashboardOnly|AgentLogin|OfflineKeyCheck)|TestT24081I|TestSupraFirmwareProfile)'
    if os.name == 'nt':
        tests = '^(TestT24081I|TestSupraFirmwareProfile|TestSupraLink(DashboardOnly|AgentLogin|OfflineKeyCheck|WindowsAgentPipe))'
    subprocess.run([go,'test','-v','-count=1','-run',tests,'./...'],cwd=installer,env=env,check=True)
    for folder, arch, machine in architectures:
        exe = Path(tmp)/(folder+'.exe')
        subprocess.run([go,'build','-trimpath','-o',exe,'.'],cwd=installer,env=dict(env,GOOS='windows',GOARCH=arch),check=True)
        name = f'{folder}/SupraLinkInstaller.exe'
        files[name] = exe.read_bytes()
files['SHA256SUMS.txt'] = ''.join(f'{sha256(data).hexdigest()}  {name}\n'
                                 for name, data in sorted(files.items())).encode()
archive = out/'SupraLink-Installer-T24081I-Fullscreen-Windows.zip'
staging = archive.with_suffix('.partial')
prefix = 'SupraLink/'
with ZipFile(staging,'w',ZIP_DEFLATED) as z:
    for name,data in sorted(files.items()):
        z.writestr(prefix+name,data)
with ZipFile(staging) as z:
    assert z.testzip() is None
    assert set(z.namelist()) == {prefix+name for name in files}
    for name,data in files.items():
        assert z.read(prefix+name) == data
    for folder,_,machine in architectures:
        exe = z.read(prefix+folder+'/SupraLinkInstaller.exe')
        check_exe(exe,machine,payload)
        print(folder, 'PE and byte-for-byte verification of', len(payload), 'embedded files passed.')
staging.replace(archive)
for name in ['BoostDeck/boostdeck-collector-qnx','BoostDeck/libBoostDeck.so']:
    print(sha256(payload[name]).hexdigest(),name)
print(sha256(archive.read_bytes()).hexdigest(),archive.name)
