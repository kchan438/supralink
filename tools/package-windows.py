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

from dashboard_payload import check_arm_elf, read_dashboard_payload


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
parser.add_argument('--payload', type=Path, default=root/'build/native/SupraLink')
parser.add_argument('--release', help='Release tag recorded in compatibility reports')
parser.add_argument('--setup', action='store_true', help='Build per-user setup with NSIS 3.11 or newer')
args = parser.parse_args()
if args.release and not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._/-]{0,127}', args.release):
    parser.error('--release must be a tag containing letters, digits, dots, underscores, slashes or hyphens')
out = root/'build'
out.mkdir(exist_ok=True)
payload = {f'SupraLink/{name}': data for name, data in read_dashboard_payload(args.payload).items()}
payload['tools/gaugedeck-fileops'] = (root/'installer/payload/tools/gaugedeck-fileops').read_bytes()
journal_dir = root/'installer/payload/tools'
if args.payload.resolve() == (out/'native/SupraLink').resolve():
    journal_dir = out/'native/tools'
journal_helper = (journal_dir/'supralink-journal-lock').read_bytes()
check_arm_elf(journal_helper, 2, 'supralink-journal-lock')
payload['tools/supralink-journal-lock'] = journal_helper
if not all(payload.values()):
    raise ValueError('Installer payload contains an empty file')
payload_manifest = ''.join(f'{sha256(data).hexdigest()}  {name}\n' for name, data in sorted(payload.items()))
build_id = args.release or 'local-' + sha256(payload_manifest.encode()).hexdigest()
files = {p.relative_to(root/'windows').as_posix():p.read_bytes() for p in (root/'windows').rglob('*')
         if p.is_file() and p.name not in {'LICENSE-EntryNav-Apps', 'setup.nsi'}}
ui = (root/'installer/index.html').read_bytes()
if b'repoToken' in ui or b'private github repository access' in ui.lower():
    raise ValueError('Obsolete GitHub token control in installer UI')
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
    if name.startswith('SupraLink/'):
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
            if ui not in exe:
                raise ValueError(f'{folder} executable is missing the verified installer UI')
            print(folder, 'PE and byte-for-byte verification of', len(payload), 'embedded files passed.')
        credential = re.compile(rb'(?:github_pat_[A-Za-z0-9_]{30,}|gh[pousr]_[A-Za-z0-9]{30,})')
        for name, data in files.items():
            if credential.search(data):
                raise ValueError(f'GitHub credential pattern in {name}')
    archive_sha = sha256(staging.read_bytes()).hexdigest()
    staging.replace(archive)
for name in ['SupraLink/supralink-collector-qnx','SupraLink/libSupraLink.so']:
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
