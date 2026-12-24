"""ROM-free tests for matched conditions and honest trial accounting."""
import unittest
from types import SimpleNamespace
from som_headless.class_lab import parse_match, require_comparable, scenario, summarize, SCHEMA


LOG = """[som-ai] LISTS LAB land springs seed 123 pilot 6 class 2 level 10 hp 80/80 mp 30/30
[som-ai] LISTS LAB land springs seed 456 pilot 6 class 2 level 10 hp 80/80 mp 24/30
[som-ai] LISTS match 1 settled: lost, rating 1200 (-12), 0 GP, 0 medals, dealt 45, taken 80, 180 frames
"""


class ClassLaboratoryTest(unittest.TestCase):
    def test_loss_is_measurement(self):
        result, why = parse_match(LOG, 2, "tactical", "springs", 0, 10, 30)
        self.assertIsNone(why)
        self.assertFalse(result["won"])
        self.assertEqual(result["dps"], 15)
        self.assertEqual(result["round_seeds"], [123, 456])
        self.assertEqual(result["round_start"][1]["mp"], 24)
        self.assertEqual(parse_match(LOG, 2, "tactical", "springs", 0, 11, 30)[1], "wrong_starting_class_level")
        self.assertEqual(parse_match(LOG, 2, "tactical", "springs", 0, 10, 99)[1], "wrong_starting_mp")

    def test_failure_is_not_a_measurement(self):
        for log, profile, land, code, reason in (
            (LOG, "tactical", "springs", 1, "harness_failure"),
            (LOG, "basic", "springs", 0, "wrong_pilot_or_class"),
            (LOG, "tactical", "ship", 0, "wrong_biome"),
            (LOG.replace("springs seed 456", "forest seed 456"), "tactical", "springs", 0, "wrong_biome"),
            (LOG.splitlines()[-1], "tactical", "springs", 0, "missing_lab_round_identity"),
            (LOG + LOG, "tactical", "springs", 0, "missing_or_multiple_settlements"),
        ):
            with self.subTest(reason=reason):
                got, why = parse_match(log, 2, profile, land, code)
                self.assertIsNone(got)
                self.assertEqual(why, reason)

    def test_baseline_requires_same_configuration(self):
        cfg = {"profile": "tactical", "land": "springs", "rom_sha256": "a", "level": 10}
        require_comparable({"schema": SCHEMA, "configuration": dict(cfg)}, cfg)
        with self.assertRaisesRegex(ValueError, "profile"):
            require_comparable({"schema": SCHEMA, "configuration": {**cfg, "profile": "basic"}}, cfg)
        with self.assertRaisesRegex(ValueError, "legacy"):
            require_comparable({"classes": {}}, cfg)
        with self.assertRaisesRegex(ValueError, "rom_sha256"):
            require_comparable({"schema": SCHEMA, "configuration": {**cfg, "rom_sha256": "b"}}, cfg)

    def test_profiles_and_finite_resources(self):
        args = SimpleNamespace(foe=7, land="springs", level=10, limit=40000, mp=30, profile="tactical")
        s = scenario(args, 2, 1)
        self.assertIn("lists_pilot tactics 1", s)
        self.assertIn("poke E187 30\npoke E186 30", s)
        args.mp, args.profile = None, "basic-healed"
        s = scenario(args, 2, 1)
        self.assertIn("lists_pilot hands 1", s)
        self.assertNotIn("poke E186", s)

    def test_invalid_trials_excluded(self):
        row = {"status": "valid", "won": False, "outcome": "lost", "frames": 180, "dps": 15,
               "taken": 80, "attacks": 5, "conversion": None, "hold": 20, "unable": 10,
               "requests": 4, "accepted": 1}
        stats = summarize([row, {"status": "timeout"}])
        self.assertEqual(stats["runs"], 2)
        self.assertEqual(stats["finished"], 1)
        self.assertEqual(stats["dps"], 15)
        self.assertEqual(stats["outcomes"]["lost"], 1)
        self.assertIsNone(stats["conversion"])
        self.assertEqual(stats["failed"], {"timeout": 1})


if __name__ == "__main__":
    unittest.main()
