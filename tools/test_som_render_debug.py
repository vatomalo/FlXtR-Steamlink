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

    @unittest.skipUnless(os.environ.get("SOM_RENDER_TEST_START"),
                         "requires a Turbo map 130 field save state")
    def test_graphics_field_composition(self):
        runner = Path(__file__).resolve().parent / "som_headless" / "run.py"
        rom = Path(os.environ["SOM_RENDER_TEST_ROM"]).resolve()
        core = Path(os.environ["SOM_RENDER_TEST_CORE"]).resolve()
        start = Path(os.environ["SOM_RENDER_TEST_START"]).resolve()
        env = dict(os.environ, SOM_HEADLESS_BASE_CORE=str(core),
                   SOM_HEADLESS_CAMERA_OFF="1", SOM_HEADLESS_ENV="FLXTR_SOM_ADAPTIVE_RENDER=0")
        for name in ("FLXTR_SOM_DEBUG_MAIN_LAYERS", "FLXTR_SOM_DEBUG_SUB_LAYERS",
                     "FLXTR_SOM_GRAPHICS"):
            env.pop(name, None)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            scenario = root / "graphics.txt"
            scenario.write_text(
                "cmd camera_off\nframes 30\nexpect u16 00DC == 130\n"
                "hold UP 30\nhold LEFT 100\nframes 20\n"
                "expect u16 00DC == 130\nexpect u8 00E4 == 1\nexpect u8 00E6 == 15\n"
                "expect u16 E002 >= 304\nexpect u16 E002 <= 336\n"
                "shot bridge\ncmd graphics_inspect\ndump after\n"
            )
            for mode in ("native", "flat", "2.5d"):
                args = [] if mode == "native" else ["--graphics", mode]
                subprocess.run(
                    [sys.executable, str(runner), "--rom", str(rom), "--start", str(start),
                     "--out", str(root / mode), *args, str(scenario)], env=env, check=True,
                )
            flat = (root / "flat" / "run.log").read_text()
            relief = (root / "2.5d" / "run.log").read_text()
            self.assertRegex(flat, r"graphics composed=[1-9]\d* terrain=[1-9]\d* relief=0 projected=0\b")
            self.assertRegex(relief, r"graphics composed=[1-9]\d* terrain=[1-9]\d* "
                                     r"relief=[1-9]\d* projected=[1-9]\d*")
            native_png = (root / "native" / "bridge.png").read_bytes()
            self.assertTrue((root / "flat" / "bridge.png").read_bytes() == native_png,
                            "flat compositor changed the bridge frame")
            self.assertTrue((root / "2.5d" / "bridge.png").read_bytes() != native_png,
                            "projection had no visible effect on the bridge frame")
            for ext in ("wram", "sram", "vram"):
                native = (root / "native" / f"after.{ext}").read_bytes()
                for mode in ("flat", "2.5d"):
                    self.assertTrue((root / mode / f"after.{ext}").read_bytes() == native,
                                    f"{mode} changed {ext} during the bridge crossing")


if __name__ == "__main__":
    unittest.main()
