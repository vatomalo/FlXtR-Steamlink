#!/usr/bin/env python3
"""Update the SOM Ultimate core on this device from its GitHub channel.

    som_core.py som-core-check|som-core-install|som-core-previous

Run from FlXtR's own folder by ROM SETTINGS (src/rom_assets_ui.h) and, on
desktop, by core_manager.py. The channel is the one scripts/publish-som-core.py
moves: som-core-channel.json names a release, its packages and their SHA-256.
Only the core file is written. Saves, states, ROMs and settings are not touched.
The replaced core stays beside the new one as <core>.previous.
"""
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import re
import shutil
import ssl
import struct
import subprocess
import sys
import tarfile
import time
import urllib.error
import urllib.parse
import urllib.request

RELEASES = 'https://github.com/vatomalo/FlXtR-Steamlink/releases/download'
CORE = 'som_ultimate_libretro'
MAX_MANIFEST = 64 * 1024
MAX_PACKAGE = 32 * 1024 * 1024
MAX_CORE = 64 * 1024 * 1024
TIME_LIMIT = 80          # below the 90 s limit of the shell's ROM worker
VERSION_MARK = re.compile(rb'SOM Ultimate standalone ([0-9A-Za-z.+-]{1,60})')


def target():
    """(package target, core file, folder) for this device."""
    machine = platform.machine().lower()
    if os.name == 'nt' and machine in ('amd64', 'x86_64'):
        return 'windows-x86_64', CORE + '.dll', Path('cores')
    if sys.platform.startswith('linux'):
        if machine in ('amd64', 'x86_64'):
            return 'linux-x86_64', CORE + '.so', Path('cores')
        folder = Path(os.environ.get('FLXTR_RETROARCH_HOME') or '/home/apps/retroarch') / 'cores/experimental'
        if machine == 'armv7l' and folder.is_dir():
            return 'steamlink-armv7', CORE + '.so', folder
    raise ValueError('No SOM core package for this device')


def trusted(url):
    parsed = urllib.parse.urlsplit(url)
    host = parsed.hostname or ''
    return (parsed.scheme == 'https' and not parsed.username and not parsed.password and
            (host == 'github.com' or host.endswith('.githubusercontent.com')))


class GithubRedirects(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, message, headers, new_url):
        if not trusted(new_url):
            raise ValueError('Refusing a redirect outside GitHub')
        return super().redirect_request(request, fp, code, message, headers, new_url)


def fetch(url, limit):
    cert = Path('certs/cacert.pem')
    context = ssl.create_default_context(cafile=str(cert) if cert.is_file() else None)
    opener = urllib.request.build_opener(GithubRedirects(), urllib.request.HTTPSHandler(context=context))
    request = urllib.request.Request(url, headers={'User-Agent': 'FlXtR-Core-Updater/1'})
    began = time.monotonic()
    data = bytearray()
    with opener.open(request, timeout=20) as response:
        while block := response.read(65536):
            data += block
            if len(data) > limit or time.monotonic() - began > TIME_LIMIT:
                raise ValueError('Core download exceeds the size or time limit')
    return bytes(data)


def channel():
    name = os.environ.get('FLXTR_SOM_CORE_CHANNEL', 'testing')
    if name not in ('testing', 'stable'):
        raise ValueError('Unknown SOM core channel')
    try:
        info = json.loads(fetch(f'{RELEASES}/som-core-channel-{name}/som-core-channel.json', MAX_MANIFEST))
    except urllib.error.HTTPError as error:
        if error.code == 404:
            raise ValueError(f'No SOM core has been published on the {name} channel yet') from error
        raise
    wanted = target()[0]
    package = next((p for p in info['packages'] if p['target'] == wanted), None)
    if not package:
        raise ValueError(f'The channel has no {wanted} package')
    # These become a URL: exact shapes only.
    if not (re.fullmatch(r'som-core-[0-9A-Za-z.-]{1,80}', info['release']) and
            re.fullmatch(r'som-ultimate-[0-9A-Za-z._-]{1,100}\.tar\.gz', package['file']) and
            re.fullmatch(r'[0-9a-f]{64}', package['sha256']) and
            re.fullmatch(r'[0-9a-f]{40}', info['commit']) and
            re.fullmatch(r'[0-9A-Za-z.-]{1,40}', info['version'])):
        raise ValueError('The SOM core channel file is not valid')
    return dict(version=f"{info['version']}+{info['commit'][:12]}",
                date=str(info.get('published_utc', ''))[:10],
                url=f"{RELEASES}/{info['release']}/{package['file']}", sha256=package['sha256'])


def version_in(data):
    found = VERSION_MARK.search(data)
    return found[1].decode() if found else 'UNKNOWN VERSION'


def core_path():
    _, name, folder = target()
    return folder / name


def installed():
    path = core_path()
    return version_in(path.read_bytes()) if path.is_file() else None


def right_machine(data, wanted):
    if wanted == 'windows-x86_64':
        if len(data) < 64 or data[:2] != b'MZ':
            return False
        at = struct.unpack_from('<I', data, 60)[0]
        return data[at:at + 6] == b'PE\0\0\x64\x86'
    kind, machine = (1, 40) if wanted == 'steamlink-armv7' else (2, 62)
    return (len(data) > 52 and data[:4] == b'\x7fELF' and data[4] == kind and data[5] == 1 and
            struct.unpack_from('<H', data, 18)[0] == machine)


def unpack(package, wanted, name):
    """The core out of a package, checked against the package's own lists."""
    files = {}
    with tarfile.open(fileobj=io.BytesIO(package), mode='r:gz') as archive:
        for member in archive:
            if member.name in (f'{wanted}/{n}' for n in (name, 'BUILD.txt', 'SHA256SUMS')):
                if not member.isfile() or member.size > MAX_CORE or member.name in files:
                    raise ValueError('Unsafe SOM core package')
                files[member.name] = archive.extractfile(member).read()
    try:
        core, build, sums = (files[f'{wanted}/{n}'] for n in (name, 'BUILD.txt', 'SHA256SUMS'))
    except KeyError:
        raise ValueError('The SOM core package is incomplete') from None
    if f'target={wanted}' not in build.decode().splitlines():
        raise ValueError('The SOM core package is for another device')
    listed = dict(reversed(line.split(maxsplit=1)) for line in sums.decode().splitlines() if line.strip())
    if listed.get(name) != hashlib.sha256(core).hexdigest():
        raise ValueError('The SOM core does not match its checksum list')
    if not right_machine(core, wanted):
        raise ValueError('The SOM core is not built for this device')
    return core


def probe(path):
    """Load the new core once in a child. Not on the Steam Link: its bundled
    Python uses musl and cannot load the firmware's glibc libraries."""
    if target()[0] == 'steamlink-armv7':
        return
    check = subprocess.run([sys.executable, '-I', str(Path(__file__).resolve()), '--probe', str(path.resolve())],
                           capture_output=True, timeout=20,
                           creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
    if check.returncode:
        raise ValueError('The new SOM core cannot load on this system')


def note(text):
    """Same record scripts/som-core-steamlink.sh keeps; it skips these lines."""
    record = core_path().parent / 'backups/som-core-deploy.txt'
    if record.is_file():
        with record.open('a') as out:
            out.write(f"{time.strftime('%Y%m%d-%H%M%S')} on-device {text}\n")


def check():
    new, old = channel(), installed()
    if old == new['version']:
        return 'current', f'UP TO DATE / {old}'
    # Hand-installed builds can be ahead of the channel, so name both.
    return 'available', f"ONLINE {new['version']} ({new['date']}) / HERE {old or 'NOT INSTALLED'} / A INSTALL"


def install():
    wanted, name, folder = target()
    new, old = channel(), installed()
    if old == new['version']:
        return 'current', f'UP TO DATE / {old}'
    package = fetch(new['url'], MAX_PACKAGE)
    if hashlib.sha256(package).hexdigest() != new['sha256']:
        raise ValueError('Downloaded SOM core has the wrong checksum / nothing changed')
    core = unpack(package, wanted, name)
    if version_in(core) != new['version']:
        raise ValueError('The SOM core is not the version its channel names / nothing changed')
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / name
    # The real extension last: Windows loads the probe by it.
    staged = folder / f'.next-{name}'
    try:
        with staged.open('wb') as out:
            out.write(core)
            out.flush()
            os.fsync(out.fileno())
        staged.chmod(0o755)
        probe(staged)
        if path.is_file():
            backup = folder / f'.previous-{name}'
            shutil.copy2(path, backup)
            os.replace(backup, folder / (name + '.previous'))
        os.replace(staged, path)
    finally:
        staged.unlink(missing_ok=True)
    note(f"installed {new['version']} replaced {old or 'none'}")
    return 'installed', f"INSTALLED {new['version']} / STARTS WITH THE NEXT GAME"


def previous():
    path = core_path()
    kept = path.with_name(path.name + '.previous')
    if not kept.is_file():
        raise ValueError('No previous SOM core is kept on this device')
    if not right_machine(kept.read_bytes(), target()[0]):
        raise ValueError('The kept SOM core is damaged / nothing changed')
    # Swap, so going back can itself be undone.
    hold = path.with_name('.hold-' + path.name)
    if path.is_file():
        shutil.copy2(path, hold)
    os.replace(kept, path)
    if hold.is_file():
        os.replace(hold, kept)
    version = installed()
    note(f'previous {version}')
    return 'installed', f'BACK TO {version} / STARTS WITH THE NEXT GAME'


ACTIONS = {'som-core-check': check, 'som-core-install': install, 'som-core-previous': previous}


def main(args):
    if len(args) == 2 and args[0] == '--probe':
        import ctypes   # desktop only; not needed on the Steam Link
        api = ctypes.CDLL(args[1]).retro_api_version
        api.restype = ctypes.c_uint
        if api() != 1:
            raise ValueError('Unsupported libretro API')
        return
    if not args or args[0] not in ACTIONS:   # the shell adds the ROM identity
        raise ValueError('Unknown SOM core action')
    state, message = ACTIONS[args[0]]()
    temp = Path('rom-assets.tsv.next')
    temp.write_text(f'{state}\t{message}\t\n', encoding='utf-8')
    os.replace(temp, 'rom-assets.tsv')


if __name__ == '__main__':
    try:
        main(sys.argv[1:])
    except urllib.error.URLError as error:
        print(f'Cannot reach GitHub: {error.reason}'[:150], file=sys.stderr)
        sys.exit(1)
    except Exception as error:
        print(str(error)[:150] or type(error).__name__, file=sys.stderr)
        sys.exit(1)
