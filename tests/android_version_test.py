#!/usr/bin/env python3
"""Two builders, one channel: a version code is never given twice."""
import importlib.util
from pathlib import Path
import unittest
ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('version_code', ROOT / 'scripts/android-version-code.py')
code = importlib.util.module_from_spec(spec)
spec.loader.exec_module(code)


class VersionCode(unittest.TestCase):
    def test_above_channel_and_floor(self):
        self.assertEqual(code.next_code(2510, 2510), 2511)   # the collision of 2026-12-24
        self.assertEqual(code.next_code(2400, 2515), 2515)
        self.assertEqual(code.next_code('2600', 2515), 2601)

    def test_workflow_asks(self):
        text = (ROOT / '.github/workflows/android.yml').read_text()
        self.assertIn('android-version-code.py --floor', text)
        self.assertNotIn('VERSION_CODE="$((2000', text)


if __name__ == '__main__':
    unittest.main()
