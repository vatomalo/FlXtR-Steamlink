import http.client
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('build_portal', Path(__file__).resolve().parents[1] / 'tools/build_portal.py')
portal = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = portal
spec.loader.exec_module(portal)


class PortalTest(unittest.TestCase):
    def test_page_has_copy_output_button_with_http_fallback(self):
        page = (Path(__file__).resolve().parents[1] / 'web/skyloft/index.html').read_text()
        self.assertIn('id="copy-output"', page)
        self.assertIn('id="download-log"', page)
        self.assertIn("'/log?full=1'", page)
        self.assertIn("'/log.txt'", page)
        self.assertIn("navigator.clipboard.writeText(value)", page)
        self.assertIn("document.execCommand('copy')", page)
        self.assertIn('id="clean-checkout"', page)
        self.assertIn("'/api/checkout/clean'", page)

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.source = root / 'source'
        self.source.mkdir()
        self.command = root / 'fake-build'
        self.command.write_text('''#!/usr/bin/env python3
import json,pathlib,sys,time
args=sys.argv[1:]
pathlib.Path('arguments.json').write_text(json.dumps(args))
if '--notes-file' in args:
    pathlib.Path('received-notes.md').write_text(pathlib.Path(args[args.index('--notes-file')+1]).read_text())
time.sleep(0.3)
out=pathlib.Path(args[args.index('--output-dir')+1]);out.mkdir()
name='FlXtR-Windows-x86_64.zip' if '--windows' in args else 'FlXtR-Android-preview.apk'
if '--som-core' in args:
    name='som-ultimate-0.9.0-alpha.1-0123456789ab-steamlink-armv7.tar.gz'
    (out/(name+'.sha256')).write_text('0'*64+'  '+name)
    (out/'unexpected.bin').write_bytes(b'not listed')
(out/name).write_bytes(b'test APK fixture')
print('Build complete.',flush=True)
''')
        self.command.chmod(0o755)
        self.config = portal.Config(self.source, root / 'state', str(self.command), {'127.0.0.1'})
        self.store = portal.Store(self.config)
        self.server = portal.ThreadingHTTPServer(('127.0.0.1', 0), portal.handler_for(self.store))
        self.server.daemon_threads = True
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.addCleanup(self.stop_server)

    def stop_server(self):
        self.server.shutdown()
        self.server.server_close()
        self.thread.join()

    def request(self, method, path, body=None, **headers):
        connection = http.client.HTTPConnection('127.0.0.1', self.server.server_port, timeout=5)
        try:
            connection.request(method, path, body=body, headers=headers)
            response = connection.getresponse()
            return response.status, response.read()
        finally:
            connection.close()

    def create(self, **values):
        payload = dict(platform='android', arch='arm64', branch='main', title='Phone build',
                       notes='- New menu\n- Literal $(touch never-execute)\n', publish=False)
        payload.update(values)
        status, response = self.request('POST', '/api/jobs', json.dumps(payload),
                                        **{'Content-Type': 'application/json', 'X-Flxtr-Request': '1'})
        return status, json.loads(response)

    def test_worker_survives_request_and_preserves_exact_notes(self):
        status, job = self.create()
        self.assertEqual(status, 202)
        for _ in range(100):
            job = self.store.read(self.store.folder(job['id']))
            if job['status'] not in ('queued', 'running'):
                break
            time.sleep(0.05)
        self.assertEqual(job['status'], 'succeeded', job)
        args = json.loads((self.source / 'arguments.json').read_text())
        self.assertIn('--no-publish', args)
        self.assertEqual(args[args.index('--arch') + 1], 'arm64')
        self.assertEqual((self.source / 'received-notes.md').read_text(), job['notes'])
        self.assertFalse((self.source / 'never-execute').exists())
        self.assertEqual(len(job['artifacts']), 1)
        code, data = self.request('GET', job['artifacts'][0]['url'])
        self.assertEqual((code, data), (200, b'test APK fixture'))
        code, log = self.request('GET', '/api/jobs/' + job['id'] + '/log')
        self.assertEqual(code, 200)
        self.assertIn('Build complete.', json.loads(log)['text'])

    def test_failed_job_retains_full_copyable_and_downloadable_output(self):
        # The live preview is intentionally only the last 64 KiB to keep
        # three-second polling light. Copy/Download must NEVER be truncated.
        identity = 'f' * 32
        folder = self.store.jobs / identity
        folder.mkdir()
        portal.atomic_json(folder / 'job.json', {
            'id': identity, 'status': 'failed', 'created': time.time(),
            'platform': 'android', 'arch': 'universal', 'branch': 'main',
            'artifacts': [], 'releases': []})
        token = 'gho_' + 'A' * 30
        log = 'START OF FAILED BUILD\n' + ('compiler output\n' * 7000)
        log += token + '\nGamezBridge symbol not found\n'
        (folder / 'build.log').write_text(log)
        base = '/api/jobs/' + identity
        code, tail = self.request('GET', base + '/log')
        tail = json.loads(tail)
        self.assertEqual(code, 200)
        self.assertFalse(tail['complete'])
        self.assertNotIn('START OF FAILED BUILD', tail['text'])
        self.assertIn('GamezBridge symbol not found', tail['text'])
        code, full = self.request('GET', base + '/log?full=1')
        full = json.loads(full)
        self.assertEqual(code, 200)
        self.assertTrue(full['complete'])
        self.assertTrue(full['text'].startswith('START OF FAILED BUILD'))
        self.assertIn('GamezBridge symbol not found', full['text'])
        self.assertNotIn(token, full['text'])
        self.assertIn('[redacted]', full['text'])
        code, download = self.request('GET', base + '/log.txt')
        self.assertEqual(code, 200)
        self.assertEqual(download.decode(), full['text'])

    def test_cross_origin_requests_are_rejected(self):
        status, _ = self.request('POST', '/api/jobs', '{}', **{
            'Content-Type': 'application/json', 'X-Flxtr-Request': '1', 'Origin': 'https://unrelated.example'})
        self.assertEqual(status, 403)
        status, _ = self.request('POST', '/api/jobs', '{}', **{'Content-Type': 'application/json'})
        self.assertEqual(status, 403)

    def test_unknown_host_and_path_are_rejected(self):
        status, _ = self.request('GET', '/api/state', Host='other.example')
        self.assertEqual(status, 403)
        status, _ = self.request('GET', '/api/jobs/../../etc/passwd')
        self.assertEqual(status, 404)

    def test_invalid_build_never_starts(self):
        for values in [dict(platform='macos'), dict(arch='x86'), dict(branch='main; echo bad'),
                       dict(branch='../main'), dict(platform='steamlink', arch='arm64'), dict(publish='yes')]:
            status, _ = self.create(**values)
            self.assertEqual(status, 400, values)
        self.assertEqual(self.store.list(), [])

    def test_windows_package_without_publication(self):
        status, job = self.create(platform='windows', arch='x86_64', publish=False)
        self.assertEqual(status, 202)
        for _ in range(100):
            job = self.store.read(self.store.folder(job['id']))
            if job['status'] not in ('queued', 'running'):
                break
            time.sleep(0.05)
        self.assertEqual(job['status'], 'succeeded', job)
        self.assertEqual(job['artifacts'][0]['name'], 'FlXtR-Windows-x86_64.zip')
        self.assertIn('--no-publish', json.loads((self.source / 'arguments.json').read_text()))

    def test_som_core_builds_only_the_core_on_its_channel(self):
        status, job = self.create(platform='som-core', arch='steamlink-armv7', channel='testing', publish=False)
        self.assertEqual(status, 202)
        for _ in range(100):
            job = self.store.read(self.store.folder(job['id']))
            if job['status'] not in ('queued', 'running'):
                break
            time.sleep(0.05)
        self.assertEqual(job['status'], 'succeeded', job)
        args = json.loads((self.source / 'arguments.json').read_text())
        self.assertEqual(args[:5], ['--som-core', '--som-target', 'steamlink-armv7', '--channel', 'testing'])
        for app in ('--android', '--steamlink', '--linux', '--windows', '--all', '--arch'):
            self.assertNotIn(app, args)
        names = [a['name'] for a in job['artifacts']]
        self.assertEqual(names, ['som-ultimate-0.9.0-alpha.1-0123456789ab-steamlink-armv7.tar.gz',
                                 'som-ultimate-0.9.0-alpha.1-0123456789ab-steamlink-armv7.tar.gz.sha256'])
        code, data = self.request('GET', job['artifacts'][0]['url'])
        self.assertEqual((code, data), (200, b'test APK fixture'))
        code, _ = self.request('GET', '/api/jobs/' + job['id'] + '/artifacts/unexpected.bin')
        self.assertEqual(code, 404)

    def test_som_core_for_all_platforms(self):
        status, job = self.create(platform='som-core', arch='all', channel='testing', publish=False)
        self.assertEqual(status, 202)
        for _ in range(100):
            job = self.store.read(self.store.folder(job['id']))
            if job['status'] not in ('queued', 'running'):
                break
            time.sleep(0.05)
        self.assertEqual(job['status'], 'succeeded', job)
        args = json.loads((self.source / 'arguments.json').read_text())
        self.assertEqual(args[:5], ['--som-core', '--som-target', 'all', '--channel', 'testing'])
        self.assertIn('--no-publish', args)
        page = (Path(__file__).resolve().parents[1] / 'web/skyloft/index.html').read_text()
        self.assertIn("if(select.dataset.kind!=='som'){select.replaceChildren(new Option('All platforms", page)

    def test_som_core_rejects_unknown_targets_and_channels(self):
        for values in [dict(platform='som-core', arch='armv7'), dict(platform='som-core', arch='universal'),
                       dict(platform='som-core', arch='steamlink-armv7', channel='nightly'),
                       dict(platform='som-core', arch='steamlink-armv7;rm')]:
            status, _ = self.create(**values)
            self.assertEqual(status, 400, values)
        self.assertEqual(self.store.list(), [])

    def test_second_job_is_rejected(self):
        folder = self.store.jobs / ('a' * 32)
        folder.mkdir()
        portal.atomic_json(folder / 'job.json', dict(id='a' * 32, status='queued', created=time.time()))
        with self.assertRaises(BlockingIOError):
            self.store.create(dict(platform='android', arch='universal', branch='main'))

    def test_clean_checkout_preserves_changes_in_recovery_stash(self):
        subprocess.run(['git', 'init', '-q', '-b', 'main', str(self.source)], check=True)
        subprocess.run(['git', '-C', str(self.source), 'config', 'user.name', 'Portal Test'], check=True)
        subprocess.run(['git', '-C', str(self.source), 'config', 'user.email', 'portal@example.invalid'], check=True)
        tracked = self.source / 'tracked.txt'
        tracked.write_text('original\n')
        subprocess.run(['git', '-C', str(self.source), 'add', 'tracked.txt'], check=True)
        subprocess.run(['git', '-C', str(self.source), 'commit', '-qm', 'fixture'], check=True)
        tracked.write_text('changed\n')
        (self.source / 'untracked.txt').write_text('keep this too\n')
        generated = self.source / 'android/.gradle/cache.bin'
        generated.parent.mkdir(parents=True)
        generated.write_text('cache\n')
        status, response = self.request('POST', '/api/checkout/clean', '', **{'X-Flxtr-Request': '1'})
        result = json.loads(response)
        self.assertEqual(status, 200, result)
        self.assertEqual(result['stash'], 'stash@{0}')
        self.assertEqual(subprocess.check_output(
            ['git', '-C', str(self.source), 'status', '--porcelain'], text=True), '')
        stash = subprocess.check_output(
            ['git', '-C', str(self.source), 'stash', 'show', '--include-untracked', '--name-only', 'stash@{0}'], text=True)
        self.assertIn('tracked.txt', stash)
        self.assertIn('untracked.txt', stash)
        self.assertFalse(generated.exists())


if __name__ == '__main__':
    unittest.main()
