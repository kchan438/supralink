"""Build the SupraLink installer app for Android phones.

Runs on Windows, macOS or Linux. Go cross-compiles the installer for Android,
the Android SDK's aapt2, d8, zipalign and apksigner build and sign the app
around it, and the JDK compiles its one activity. Needs:

  - Go, as for the other installers;
  - a JDK 17 or later (JAVA_HOME or java, javac and keytool on PATH);
  - an Android SDK with build-tools and a platform (ANDROID_HOME);
  - for the x86_64 and armeabi-v7a ABIs only, an Android NDK (ANDROID_NDK_HOME):
    Go links those through the NDK's clang. arm64-v8a needs no NDK;
  - a keystore. A missing one is made. Its password is taken from
    SUPRALINK_KEYSTORE_PASSWORD. Keep the keystore: an update installs over the
    app only when it is signed with the same key.
"""
from hashlib import sha256
from pathlib import Path
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

from dashboard_payload import read_dashboard_payload

PACKAGE = 'com.github.kchan438.supralink.installer'
EXECUTABLE = 'libsupralinkinstaller.so'
# Android ABI: Go architecture, extra environment, ELF machine, program interpreter,
# and the NDK compiler for ABIs that Go links only with cgo (None: no NDK needed).
ABIS = {
    'arm64-v8a': ('arm64', {}, 183, b'/system/bin/linker64', None),
    'armeabi-v7a': ('arm', {'GOARM': '7'}, 40, b'/system/bin/linker\0', 'armv7a-linux-androideabi'),
    'x86_64': ('amd64', {}, 62, b'/system/bin/linker64', 'x86_64-linux-android'),
}
LICENSES = ('Go.txt', 'ID6Apps.txt', 'NBT-AAD-LICENSE.md', 'NBT-AAD-NOTICE.txt',
            'golang-x-crypto.txt', 'golang-x-sys.txt')
MIN_SDK = 26


def release_tag(value):
    """A release number that is safe in file names."""
    if len(value) > 32 or '..' in value or not re.fullmatch(r'v?[0-9][A-Za-z0-9.+-]*[A-Za-z0-9]|v?[0-9]', value):
        raise argparse.ArgumentTypeError('expected a release number such as v0.1.0-beta.7')
    return value


def newest(folder, pattern):
    """The entry of folder with the highest version number that matches pattern."""
    def key(path):
        return [int(n) for n in re.findall(r'\d+', path.name)]
    found = sorted((p for p in folder.glob(pattern) if p.is_dir()), key=key)
    if not found:
        raise SystemExit(f'No {pattern} in {folder}')
    return found[-1]


def java_tool(name):
    home = os.environ.get('JAVA_HOME')
    suffix = '.exe' if os.name == 'nt' else ''
    if home and (Path(home)/'bin'/(name + suffix)).exists():
        return str(Path(home)/'bin'/(name + suffix))
    found = shutil.which(name)
    if not found:
        raise SystemExit(f'{name} not found: install a JDK 17 or later and set JAVA_HOME')
    return found


def ndk_compiler(triple):
    ndk = Path(os.environ.get('ANDROID_NDK_HOME') or os.environ.get('ANDROID_NDK_ROOT') or '')
    host = {'nt': 'windows-x86_64', 'posix': 'darwin-x86_64' if sys.platform == 'darwin' else 'linux-x86_64'}[os.name]
    compiler = ndk/'toolchains/llvm/prebuilt'/host/'bin'/f'{triple}{MIN_SDK}-clang{".cmd" if os.name == "nt" else ""}'
    if not compiler.exists():
        raise SystemExit(f'This ABI needs the Android NDK: set ANDROID_NDK_HOME ({compiler} not found)')
    return str(compiler)


def check_elf(data, abi, embedded):
    _, _, machine, interpreter, _ = ABIS[abi]
    if data[:4] != b'\x7fELF' or struct.unpack_from('<H', data, 18)[0] != machine:
        raise ValueError(f'Incorrect Android architecture for {abi}')
    if interpreter not in data:
        raise ValueError(f'The {abi} installer is not an Android program')
    for name, contents in embedded.items():
        if contents not in data:
            raise ValueError(f'Android installer for {abi} is missing embedded {name}')


root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--payload', type=Path, default=root/'build/native/SupraLink')
parser.add_argument('--release', type=release_tag, help='Release number for the app name and compatibility reports')
parser.add_argument('--abi', action='append', choices=sorted(ABIS),
                    help='Android ABI to include, repeatable (default arm64-v8a, which nearly every phone uses)')
parser.add_argument('--keystore', type=Path, required=True)
parser.add_argument('--key-alias', default='supralink')
parser.add_argument('--version-code', type=int, default=int(time.time()) // 60,
                    help='Must grow from build to build for an update to install (default: minutes since 1970)')
args = parser.parse_args()
abis = args.abi or ['arm64-v8a']
password = os.environ.get('SUPRALINK_KEYSTORE_PASSWORD')
if not password or len(password) < 6:
    raise SystemExit('Set SUPRALINK_KEYSTORE_PASSWORD to the keystore password (6 characters or more)')
sdk = Path(os.environ.get('ANDROID_HOME') or os.environ.get('ANDROID_SDK_ROOT') or '')
if not (sdk/'build-tools').is_dir():
    raise SystemExit('Set ANDROID_HOME to an Android SDK with build-tools and a platform')
build_tools = newest(sdk/'build-tools', '*')
platform = newest(sdk/'platforms', 'android-*')/'android.jar'
exe = '.exe' if os.name == 'nt' else ''
aapt2, zipalign = str(build_tools/('aapt2' + exe)), str(build_tools/('zipalign' + exe))
java, javac, keytool = java_tool('java'), java_tool('javac'), java_tool('keytool')

out = root/'build/android'
out.mkdir(parents=True, exist_ok=True)
payload = {f'SupraLink/{name}': data for name, data in read_dashboard_payload(args.payload).items()}
payload['tools/gaugedeck-fileops'] = (root/'installer/payload/tools/gaugedeck-fileops').read_bytes()
if not all(payload.values()):
    raise ValueError('Installer payload contains an empty file')
payload_manifest = ''.join(f'{sha256(data).hexdigest()}  {name}\n' for name, data in sorted(payload.items()))
build_id = args.release or 'local-' + sha256(payload_manifest.encode()).hexdigest()
version_name = args.release or 'local-' + sha256(payload_manifest.encode()).hexdigest()[:12]

if not args.keystore.exists():
    args.keystore.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run([keytool, '-genkeypair', '-keystore', str(args.keystore), '-storetype', 'PKCS12',
                    '-alias', args.key_alias, '-keyalg', 'RSA', '-keysize', '3072', '-validity', '10000',
                    '-dname', 'CN=SupraLink Installer', '-storepass:env', 'SUPRALINK_KEYSTORE_PASSWORD',
                    '-keypass:env', 'SUPRALINK_KEYSTORE_PASSWORD'], check=True)
    print('Made keystore', args.keystore)

go = os.environ.get('GO', 'go')
env = dict(os.environ, CGO_ENABLED='0', GOPROXY='off', GOTOOLCHAIN='local', GOSUMDB='off', GOFLAGS='-mod=readonly')
files = {}
with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    installer = tmp/'installer'
    shutil.copytree(root/'installer', installer, ignore=shutil.ignore_patterns('payload'))
    for name, data in payload.items():
        (installer/'payload'/name).parent.mkdir(parents=True, exist_ok=True)
        (installer/'payload'/name).write_bytes(data)
    subprocess.run([go, 'version'], check=True, env=env)
    test_env = dict(env, SUPRALINK_TEST_SOURCE_DIR=str(root/'installer'))
    test_env.pop('GOOS', None)
    test_env.pop('GOARCH', None)
    subprocess.run([go, 'test', '-count=1', './...'], cwd=installer, env=test_env, check=True)
    for abi in abis:
        arch, extra, _, _, triple = ABIS[abi]
        if triple:
            extra = dict(extra, CGO_ENABLED='1', CC=ndk_compiler(triple))
        program = tmp/abi
        subprocess.run([go, 'build', '-buildvcs=false', '-trimpath', '-ldflags', f'-s -w -X main.dashboardRelease={build_id}',
                        '-o', program, '.'], cwd=installer, env=dict(env, GOOS='android', GOARCH=arch, **extra), check=True)
        data = program.read_bytes()
        check_elf(data, abi, payload)
        files[f'lib/{abi}/{EXECUTABLE}'] = data
    for name in LICENSES:
        files[f'assets/licenses/{name}'] = (root/'windows/Licenses'/name).read_bytes()

    android = root/'android'
    subprocess.run([aapt2, 'compile', '--dir', str(android/'res'), '-o', str(tmp/'res.zip')], check=True)
    base = tmp/'base.apk'
    subprocess.run([aapt2, 'link', '-o', str(base), '-I', str(platform), '--manifest', str(android/'AndroidManifest.xml'),
                    '--version-code', str(args.version_code), '--version-name', version_name, str(tmp/'res.zip')], check=True)
    sources = sorted(str(p) for p in (android/'src').rglob('*.java'))
    subprocess.run([javac, '--release', '11', '-encoding', 'UTF-8', '-Xlint:all', '-Werror', '-classpath', str(platform),
                    '-d', str(tmp/'classes'), *sources], check=True)
    classes = sorted(str(p) for p in (tmp/'classes').rglob('*.class'))
    (tmp/'dex').mkdir()
    subprocess.run([java, '-cp', str(build_tools/'lib/d8.jar'), 'com.android.tools.r8.D8', '--release',
                    '--min-api', str(MIN_SDK), '--lib', str(platform), '--output', str(tmp/'dex'), *classes], check=True)
    files['classes.dex'] = (tmp/'dex/classes.dex').read_bytes()

    unsigned = tmp/'unsigned.apk'
    with ZipFile(base) as source, ZipFile(unsigned, 'w') as target:
        for info in source.infolist():
            target.writestr(info, source.read(info))
        for name, data in sorted(files.items()):
            info = ZipInfo(name, date_time=(1981, 1, 1, 0, 0, 0))
            info.compress_type = ZIP_DEFLATED
            target.writestr(info, data)
    aligned = tmp/'aligned.apk'
    subprocess.run([zipalign, '-p', '-f', '4', str(unsigned), str(aligned)], check=True)
    stem = f'SupraLink-{args.release}-Installer-Android' if args.release else 'SupraLink-Installer-Android'
    apk = out/(stem + '.apk')
    signed = tmp/apk.name
    apksigner = [java, '-jar', str(build_tools/'lib/apksigner.jar')]
    subprocess.run([*apksigner, 'sign', '--ks', str(args.keystore), '--ks-key-alias', args.key_alias,
                    '--ks-pass', 'env:SUPRALINK_KEYSTORE_PASSWORD', '--key-pass', 'env:SUPRALINK_KEYSTORE_PASSWORD',
                    '--min-sdk-version', str(MIN_SDK), '--out', str(signed), str(aligned)], check=True)
    subprocess.run([*apksigner, 'verify', '--min-sdk-version', str(MIN_SDK), str(signed)], check=True)
    badging = subprocess.run([aapt2, 'dump', 'badging', str(signed)], check=True, capture_output=True, text=True).stdout
    for expected in (f"package: name='{PACKAGE}' versionCode='{args.version_code}' versionName='{version_name}'",
                     f"minSdkVersion:'{MIN_SDK}'", "targetSdkVersion:'28'",
                     "native-code: " + ' '.join(f"'{abi}'" for abi in sorted(abis))):
        if expected not in badging:
            raise ValueError(f'App manifest check failed: {expected}\n{badging}')
    with ZipFile(signed) as z:
        for name, data in files.items():
            if z.read(name) != data:
                raise ValueError(f'App readback failed for {name}')
        for abi in abis:
            check_elf(z.read(f'lib/{abi}/{EXECUTABLE}'), abi, payload)
            print(abi, 'ELF and byte-for-byte verification of', len(payload), 'embedded files passed.')
    apk_sha = sha256(signed.read_bytes()).hexdigest()
    shutil.copyfile(signed, apk)
for name in ['SupraLink/supralink-collector-qnx', 'SupraLink/libSupraLink.so']:
    print(sha256(payload[name]).hexdigest(), name)
print(apk_sha, apk.name)
