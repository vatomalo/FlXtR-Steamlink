"""Opt-in pixel regression for the native Potos Falls environmental tint."""

import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib


def headless_rgb(path):
    """Read the fixed RGB PNG encoding emitted by som_headless/run.py."""
    data = path.read_bytes()
    cursor, compressed = 8, bytearray()
    while cursor < len(data):
        size, tag = struct.unpack_from(">I4s", data, cursor)
        chunk = data[cursor + 8:cursor + 8 + size]
        cursor += size + 12
        if tag == b"IHDR":
            width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", chunk)
            if (depth, color, interlace) != (8, 2, 0):
                raise ValueError("expected simple RGB PNG")
        elif tag == b"IDAT":
            compressed.extend(chunk)
    raw = zlib.decompress(compressed)
    pitch = 3 * width + 1
    if len(raw) != height * pitch or any(raw[::pitch]):
        raise ValueError("expected filter-zero RGB rows")
    return width, height, [raw[y * pitch + 1:(y + 1) * pitch] for y in range(height)]


REQUIRED = ("SOM_ENV_TEST_ROM", "SOM_ENV_TEST_CORE", "SOM_ENV_TEST_STATE")


@unittest.skipUnless(all(os.environ.get(key) for key in REQUIRED),
                     "requires a local Turbo ROM, patched core and Potos Falls state")
class TestEnvironmentNativeRender(unittest.TestCase):
    def test_ice_changes_only_three_native_tiles(self):
        runner = Path(__file__).resolve().parent / "som_headless" / "run.py"
        rom, core, state = (Path(os.environ[key]).resolve() for key in REQUIRED)
        env = dict(os.environ, SOM_HEADLESS_BASE_CORE=str(core), SOM_HEADLESS_CAMERA_OFF="1",
                   SOM_HEADLESS_ENV="FLXTR_SOM_ENVIRONMENT=1")
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            results = []
            for label, command in (("control", "env_inspect"), ("ice", "env_impact_2_27_25")):
                scenario = root / f"{label}.txt"
                scenario.write_text(
                    f"expect u16 00DC == 128\nframes 6\n"
                    f"expect u16 00A8 == 360\nexpect u16 00AA == 328\n"
                    f"cmd {command}\nframes 2\nshot environment\n"
                )
                output = root / label
                subprocess.run([sys.executable, str(runner), "--rom", str(rom), "--start",
                                str(state), "--out", str(output), str(scenario)], env=env, check=True)
                results.append(headless_rgb(output / "environment.png"))
            width, height, control = results[0]
            self.assertEqual(results[1][:2], (width, height))
            self.assertEqual((width, height), (512, 448))
            touched = set()
            for y, (before, after) in enumerate(zip(control, results[1][2])):
                for x in range(width):
                    if before[3*x:3*x+3] != after[3*x:3*x+3]:
                        # Native Snes9x scanline VOffset includes its +1 bias.
                        touched.add(((x // 2 + 360) // 16, (y // 2 + 329) // 16))
            self.assertEqual(touched, {(27, 25), (28, 25), (27, 26)})


if __name__ == "__main__":
    unittest.main()
