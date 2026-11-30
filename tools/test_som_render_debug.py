"""Headless native layer check with a locally supplied Turbo ROM and patched core."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


@unittest.skipUnless(
    os.environ.get("SOM_RENDER_TEST_ROM") and os.environ.get("SOM_RENDER_TEST_CORE"),
    "requires SOM_RENDER_TEST_ROM and SOM_RENDER_TEST_CORE",
)
class TestNativeRenderDebug(unittest.TestCase):
    def test_turbo_title_layers(self):
        runner = Path(__file__).resolve().parent / "som_headless" / "run.py"
        rom = Path(os.environ["SOM_RENDER_TEST_ROM"]).resolve()
        core = Path(os.environ["SOM_RENDER_TEST_CORE"]).resolve()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            scenario = root / "layers.txt"
            scenario.write_text("frames 900\nshot title\n")

            def frame(label, main=None, sub=None):
                env = dict(os.environ, SOM_HEADLESS_BASE_CORE=str(core),
                           SOM_HEADLESS_CAMERA_OFF="1")
                for name in ("FLXTR_SOM_DEBUG_MAIN_LAYERS", "FLXTR_SOM_DEBUG_SUB_LAYERS"):
                    env.pop(name, None)
                env["SOM_HEADLESS_ENV"] = "" if main is None else (
                    f"FLXTR_SOM_DEBUG_MAIN_LAYERS={main} FLXTR_SOM_DEBUG_SUB_LAYERS={sub}"
                )
                output = root / label
                subprocess.run(
                    [sys.executable, str(runner), "--rom", str(rom), "--start", "-",
                     "--out", str(output), str(scenario)],
                    env=env, check=True,
                )
                if main is not None:
                    self.assertIn(f"native debug layers main=0x{main:02x} sub=0x{sub:02x}",
                                  (output / "run.log").read_text())
                return (output / "title.png").read_bytes()

            normal = frame("normal")
            self.assertEqual(frame("all", 31, 31), normal)
            self.assertEqual(frame("bg2_main", 2, 0), normal)
            blank = frame("blank", 0, 0)
            self.assertNotEqual(blank, normal)
            self.assertEqual(frame("bg2_sub", 0, 2), blank)


if __name__ == "__main__":
    unittest.main()
