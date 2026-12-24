"""Regression tests for the deterministic metrics (synthetic records only)."""
import json
from pathlib import Path
import tempfile
import unittest
from som_combat_review import aggregate


def rec(record_type, **kwargs):
    return {"v": 1, "type": record_type, "frame": 60, **kwargs}


class CombatReviewTest(unittest.TestCase):
    def test_attribution_and_sessions(self):
        common = {"hero": 0, "class": 2, "p1_slot": 0}
        attack = rec("attack", **common, attack_id=1, enemies=1)
        action = rec("action", **common, action="jutsu", variant=3, accepted=1)
        sample = rec("sample", **common, hp=10, max_hp=100, mp=0, attacking=1)
        damage = rec("event", seq=50, owner=0, target=3, **{
            "class": 2, "target_class": 255, "kind": 2, "source": 1,
            "ability": 0, "flags": 1, "damage": 15, "attack_id": 1})
        shared = {**damage, "seq": 51, "flags": 3, "damage": 90}
        spell = {**damage, "seq": 53, "owner": 255, "class": 255, "source": 3, "damage": 30}
        records = [rec("begin"), attack, sample, action, {**action, "accepted": 0},
                   damage, damage, shared, spell, rec("begin"), attack]
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "combat.log"
            p.write_text("".join("COMBAT_USAGE " + json.dumps(r) + "\n" for r in records)
                         + "COMBAT_USAGE broken\n", encoding="utf-8")
            m = aggregate([p], "synthetic")
        ninja = m["classes"]["Ninjutsu"]
        self.assertEqual(ninja["weapon_damage_conversion_percent"], 50)
        self.assertEqual(ninja["confirmed_damage_to_monster_slots"], 15)
        self.assertEqual(ninja["low_hp_samples"], 1)
        self.assertEqual(m["skill_handlers"][0]["requests"], 2)
        self.assertEqual(m["skill_handlers"][0]["refused"], 1)
        self.assertEqual(m["quality"]["duplicate_events"], 1)
        self.assertEqual(m["quality"]["missing_event_sequences"], 1)
        self.assertEqual(m["quality"]["invalid_records"], 1)
        self.assertEqual(m["quality"]["shared_damage_events"], 1)
        self.assertEqual(m["damage_by_source"]["spell"], 30)
        self.assertEqual(m["quality"]["sessions"], 2)

    def test_legacy_unknown_not_guessed(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "old.log"
            p.write_text("[som-ai] CEV f20 damage weapon: BOY -> monster 0 gen 1, 15 [confirmed]\n")
            m = aggregate([p], "playtest")
        self.assertEqual(m["classes"], {})
        self.assertEqual(m["quality"], {})

    def test_stealth_samples_separate_from_bonuses(self):
        common = {"hero": 0, "class": 2, "hidden": 1, "opportunity": 1, "bonus": 0}
        sample = rec("stealth", **common, phase="sample")
        ambush = {**sample, "phase": "ambush", "bonus": 25, "hidden": 0, "opportunity": 0}
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "stealth.log"
            records = [rec("begin"), sample, {**sample, "hidden": 0, "opportunity": 0}, ambush,
                       {**ambush, "bonus": 0}, {**sample, "hidden": 0}]
            p.write_text("".join("COMBAT_USAGE " + json.dumps(r) + "\n" for r in records), encoding="utf-8")
            m = aggregate([p], "synthetic")
        nina = m["classes"]["Ninjutsu"]
        self.assertEqual(nina["stealth_near_enemy_samples"], 2)
        self.assertEqual(nina["stealth_hidden_percent"], 50)
        self.assertEqual(nina["ambush_opportunity_samples"], 1)
        self.assertEqual(nina["ambush_reveals"], 2)
        self.assertEqual(nina["ambush_nonzero_bonus_events"], 1)
        self.assertEqual(nina["ambush_bonus_queued"], 25)
        self.assertEqual(m["quality"]["invalid_records"], 1)


if __name__ == "__main__":
    unittest.main()
