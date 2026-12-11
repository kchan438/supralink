"""Start a built SupraLink installer without a browser and use its local app API.

Usage: python3 check_local_app.py [launcher ...] PATH_TO_INSTALLER
For example `arch -x86_64 x86_64/SupraLinkInstaller` runs the Intel build on Apple silicon.
The check never names a head unit, so the installer only searches the local ENET
adapters for one. No connection to a car is made unless one answers.
"""
import json
import subprocess
import sys
import urllib.error
import urllib.request


def post(url, action, body, origin):
    request = urllib.request.Request(url + action, data=json.dumps(body).encode(), method='POST',
                                     headers={'Origin': origin, 'Content-Type': 'application/json'})
    with urllib.request.urlopen(request, timeout=90) as response:
        return json.load(response)


def main(command):
    process = subprocess.Popen(command + ['-no-browser'], stdout=subprocess.PIPE, text=True)
    try:
        url = process.stdout.readline().strip()
        if not (url.startswith('http://127.0.0.1:') and url.endswith('/')):
            raise AssertionError(f'unexpected local app address: {url!r}')
        origin = '/'.join(url.split('/')[:3])
        page = urllib.request.urlopen(url, timeout=30).read().decode()
        if '<title>SupraLink Installer' not in page:
            raise AssertionError('the installer page did not load')
        try:
            post(url, 'local-keys', {}, 'http://example.invalid')
            raise AssertionError('a request from another site was accepted')
        except urllib.error.HTTPError as error:
            if error.code != 403:
                raise
        keys = post(url, 'local-keys', {}, origin)
        if not keys.get('Result'):
            raise AssertionError(f'no SSH agent status: {keys}')
        check = post(url, 'install', {'Apps': ['SupraLink'], 'CheckOnly': True}, origin)
        if check.get('State') or not check.get('Message'):
            raise AssertionError(f'unexpected compatibility result without a car: {check}')
        closed = post(url, 'quit', {}, origin)
        if closed.get('Result') != 'Installer closed.':
            raise AssertionError(f'unexpected quit reply: {closed}')
        if process.wait(timeout=15) != 0:
            raise AssertionError(f'installer exited with {process.returncode}')
        print('Local app checks passed:', keys['Result'], '|', check['Message'])
    finally:
        if process.poll() is None:
            process.kill()


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
