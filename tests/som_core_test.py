"""SOM core updater: channel checks, package checks, swap and way back. No network."""
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import struct
import tarfile
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('som_core', ROOT / 'tools/som_core.py')
som = importlib.util.module_from_spec(spec)
spec.loader.exec_module(som)
NAME = 'som_ultimate_libretro.so'
LINK = 'steamlink-armv7'


def core(commit, machine=40):
    head = bytearray(64)
    head[:6] = b'\x7fELF\x01\x01'
    struct.pack_into('<H', head, 18, machine)
    return bytes(head) + f'\0(SOM Ultimate standalone 0.9.0-alpha.1+{commit[:12]})\n'.encode()


def package(binary, target=LINK, listed=None, extra=None):
    sums = f'{listed or hashlib.sha256(binary).hexdigest()}  {NAME}\n'
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode='w:gz') as archive:
        for name, data in [(NAME, binary), ('BUILD.txt', f'name=SOM\ntarget={target}\n'.encode()),
                           ('SHA256SUMS', sums.encode()), ('README.md', b'text')]:
            info = tarfile.TarInfo(f'{LINK}/{name}')
            info.size = len(data)
            archive.addfile(info, io.BytesIO(data))
        if extra:
            archive.addfile(extra)
    return out.getvalue()


class SomCoreTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='som core ø ')
        self.addCleanup(temp.cleanup)
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(temp.name)
        self.folder = Path('experimental')
        self.folder.mkdir()
        self.path = self.folder / NAME
        self.web = {}
        for name, value in [('target', lambda: (LINK, NAME, self.folder)), ('fetch', self.fetch)]:
            p = patch.object(som, name, value)
            p.start()
            self.addCleanup(p.stop)

    def fetch(self, url, limit):
        self.assertTrue(som.trusted(url))
        return self.web[url]

    def publish(self, build, data=None, **changes):
        data = data or package(core(build))
        tag = f'som-core-0.9.0-alpha.1-{build[:12]}'
        file = f'som-ultimate-0.9.0-alpha.1-{build[:12]}-{LINK}.tar.gz'
        info = dict(channel='testing', version='0.9.0-alpha.1', commit=build, release=tag,
                    published_utc='2026-12-25T10:00:00Z',
                    packages=[dict(target=LINK, file=file, sha256=hashlib.sha256(data).hexdigest())])
        info.update(changes)
        self.web[f'{som.RELEASES}/som-core-channel-testing/som-core-channel.json'] = json.dumps(info).encode()
        self.web[f'{som.RELEASES}/{tag}/{file}'] = data

    def test_check_install_update_and_back(self):
        one, two = 'a' * 40, 'b' * 40
        self.publish(one)
        state, message = som.check()
        self.assertEqual(state, 'available')
        self.assertIn('NOT INSTALLED', message)
        self.assertFalse(self.path.exists())          # a check changes nothing
        self.assertEqual(som.install()[0], 'installed')
        self.assertEqual(som.check()[0], 'current')
        self.assertEqual(som.install()[0], 'current')
        self.publish(two)
        self.assertEqual(som.check()[0], 'available')
        self.assertEqual(som.install()[0], 'installed')
        self.assertEqual(som.installed(), '0.9.0-alpha.1+' + 'b' * 12)
        self.assertTrue(os.access(self.path, os.X_OK))
        som.previous()
        self.assertEqual(som.installed(), '0.9.0-alpha.1+' + 'a' * 12)
        som.previous()                                 # and forward again
        self.assertEqual(som.installed(), '0.9.0-alpha.1+' + 'b' * 12)
        self.assertEqual(sorted(p.name for p in self.folder.iterdir()), [NAME, NAME + '.previous'])

    def test_bad_packages_change_nothing(self):
        good, new = 'a' * 40, 'b' * 40
        self.publish(good)
        som.install()
        before = self.path.read_bytes()
        link = tarfile.TarInfo(f'{LINK}/{NAME}')
        link.type, link.linkname = tarfile.SYMTYPE, '/etc/passwd'
        cases = [package(core(new), target='linux-x86_64'), package(core(new), listed='0' * 64),
                 package(core(new, machine=62)), package(core('c' * 40)), package(core(new), extra=link)]
        for data in cases:
            self.publish(new, data)
            with self.assertRaises(ValueError):
                som.install()
        self.publish(new, packages=[dict(target=LINK, sha256='0' * 64,
                     file=f'som-ultimate-0.9.0-alpha.1-{new[:12]}-{LINK}.tar.gz')])
        with self.assertRaisesRegex(ValueError, 'wrong checksum'):
            som.install()
        self.assertEqual(self.path.read_bytes(), before)
        self.assertEqual([p.name for p in self.folder.iterdir()], [NAME])
        with self.assertRaisesRegex(ValueError, 'No previous'):
            som.previous()

    def test_an_interrupted_install_keeps_the_working_core(self):
        good, new = 'a' * 40, 'b' * 40
        self.publish(good)
        som.install()
        before = self.path.read_bytes()
        self.publish(new)
        url = next(u for u in self.web if new[:12] in u)
        whole = self.web[url]
        self.web[url] = whole[:len(whole) // 2]                   # the line drops halfway
        with self.assertRaisesRegex(ValueError, 'wrong checksum'):
            som.install()
        self.web[url] = whole
        for owner, step in ((os, 'fsync'), (os, 'replace'), (som.shutil, 'copy2')):   # no room, or the power goes
            with patch.object(owner, step, side_effect=OSError(28, 'No space left on device')):
                with self.assertRaises(OSError):
                    som.install()
            self.assertEqual(self.path.read_bytes(), before, step)
            self.assertFalse((self.folder / f'.next-{NAME}').exists(), step)
        self.assertEqual(som.install()[0], 'installed')           # and the next try works

    def test_a_damaged_previous_core_is_not_brought_back(self):
        for build in ('a' * 40, 'b' * 40):
            self.publish(build)
            som.install()
        now = self.path.read_bytes()
        kept = self.path.with_name(NAME + '.previous')
        for damaged in (b'', kept.read_bytes()[:30], core('a' * 40, machine=62)):
            kept.write_bytes(damaged)
            with self.assertRaisesRegex(ValueError, 'damaged'):
                som.previous()
            self.assertEqual(self.path.read_bytes(), now)

    def test_channel_names_stay_inside_the_repository(self):
        for bad in (dict(release='../../../evil'), dict(commit='main'), dict(version='1/2'),
                    dict(packages=[dict(target=LINK, file='../x.tar.gz', sha256='0' * 64)]), dict(packages=[])):
            self.publish('a' * 40, **bad)
            with self.assertRaises(ValueError):
                som.check()
        for url in ('http://github.com/x', 'https://github.com.evil.test/x', 'https://a@github.com/x',
                    'https://evilgithubusercontent.com/x'):
            self.assertFalse(som.trusted(url))

    def test_every_published_target_name_is_accepted(self):
        names = importlib.util.spec_from_file_location('publish', ROOT / 'scripts/publish-som-core.py')
        publish = importlib.util.module_from_spec(names)
        names.loader.exec_module(publish)
        for wanted in publish.TARGETS:
            self.publish('a' * 40, packages=[dict(target=wanted, sha256='0' * 64,
                         file=f'som-ultimate-0.9.0-alpha.1-{"a" * 12}-{wanted}.tar.gz')])
            with patch.object(som, 'target', return_value=(wanted, NAME, self.folder)):
                self.assertEqual(som.check()[0], 'available')

    def test_report_for_the_shell(self):
        self.publish('a' * 40)
        som.main(['som-core-check', '0123456789abcdef'])
        self.assertTrue(Path('rom-assets.tsv').read_text().startswith('available\tONLINE 0.9.0-alpha.1+aaaaaaaaaaaa'))


if __name__ == '__main__':
    unittest.main()
