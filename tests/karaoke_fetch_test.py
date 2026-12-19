"""Exercise the Steam Link guide helper with complete and interrupted transfers."""

import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import unittest


FETCHER = Path(__file__).resolve().parents[1] / 'packaging' / 'karaoke-guide-fetch.sh'
VIDEO = 'abcdefghijk'


class KaraokeFetchTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.app = Path(temporary.name)
        shutil.copy(FETCHER, self.app)
        self.bin = self.app / 'bin'
        self.bin.mkdir()
        self.player = self.app / 'ultrastardx'
        self.player.mkdir()
        (self.player / 'run.sh').touch(mode=0o755)
        self.fake('sleep', 'exit 0')

    def fake(self, name, script):
        command = self.bin / name
        command.write_text('#!/bin/sh\nset -eu\n' + script + '\n')
        command.chmod(0o755)

    def fetch(self, *options):
        env = dict(os.environ, PATH=f"{self.bin}:{os.environ['PATH']}")
        return subprocess.run(['sh', 'karaoke-guide-fetch.sh', VIDEO, '歌手 - 歌曲（伴奏）', *options],
                              cwd=self.app, env=env, capture_output=True, text=True, timeout=10)

    def test_lock_left_by_a_power_cut_expires(self):
        self.fake('curl', 'while [ "$#" -gt 0 ]; do [ "$1" != -o ] || output=$2; shift; done\n'
                          "printf 'FLXTR-KARAOKE-1\\nL\\t1\\t2\\ta\\n' > \"$output\"; printf 200")
        lock = self.app / 'karaoke-guides' / f'{VIDEO}.guide.lock'
        lock.mkdir(parents=True)
        (lock / 'download').write_text('partial')
        self.assertEqual(self.fetch().returncode, 0)
        guide = self.app / 'karaoke-guides' / f'{VIDEO}.flxguide'
        self.assertFalse(guide.exists())
        os.utime(lock, (1, 1))
        self.assertEqual(self.fetch().returncode, 0)
        self.assertTrue(guide.exists())
        self.assertFalse(lock.exists())

    def test_partial_success_response_retries_over_direct_connection(self):
        assets = {'song.txt': 'scoring chart', 'audio.mp3': 'audio', 'video.mp4': 'video'}
        with tarfile.open(self.app / 'response.tar', 'w') as archive:
            for name, contents in assets.items():
                (self.app / name).write_text(contents)
                archive.add(self.app / name, arcname=name)
        self.fake('curl', '''
output= proxied=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        -o) shift; output=$1;;
        --socks5-hostname) proxied=1;;
    esac
    shift
done
printf 200
if [ "$proxied" = 1 ]; then
    printf incomplete > "$output"
    exit 18
fi
cp response.tar "$output"
''')
        result = self.fetch('--ultrastar')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        folder = self.player / 'songs' / f'mtv-{VIDEO}'
        self.assertEqual({p.name: p.read_text() for p in folder.iterdir()}, assets)

    def test_terminal_failure_marker_is_cleared_by_a_successful_retry(self):
        self.fake('curl', '''
while [ "$1" != -o ]; do shift; done
printf 'source unavailable' > "$2"
printf 404
''')
        self.assertEqual(self.fetch().returncode, 1)
        guide = self.app / 'karaoke-guides' / f'{VIDEO}.flxguide'
        failure = guide.with_suffix('.flxguide.failed')
        self.assertEqual(failure.read_text().strip(), 'source unavailable')
        self.assertFalse(guide.exists())
        self.fake('curl', '''
while [ "$1" != -o ]; do shift; done
printf 'FLXTR-KARAOKE-1\nL\t0\t1000\t歌詞\n' > "$2"
printf 200
''')
        self.assertEqual(self.fetch().returncode, 0)
        self.assertIn('歌詞', guide.read_text())
        self.assertFalse(failure.exists())

    def test_mandarin_fetch_upgrades_existing_hanzi_only_guide(self):
        directory = self.app / 'karaoke-guides'
        directory.mkdir()
        guide = directory / f'{VIDEO}.flxguide'
        guide.write_text('FLXTR-KARAOKE-1\nL\t0\t1000\t歌詞\n')
        self.fake('curl', '''
output= language=
while [ "$#" -gt 0 ]; do
    case "$1" in
        -o) shift; output=$1;;
        language=zh) language=zh;;
    esac
    shift
done
test "$language" = zh
printf 'FLXTR-KARAOKE-1\nL\t0\t1000\t歌詞\nR\t0\t1000\tgēcí\n' > "$output"
printf 200
''')
        self.assertEqual(self.fetch('--mandarin').returncode, 0)
        self.assertIn('gēcí', guide.read_text())


if __name__ == '__main__':
    unittest.main()
