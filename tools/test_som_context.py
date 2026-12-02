import sqlite3
import unittest

from som_context import EnemyKnowledge, foe_brief, ground_brief, heading_of
from som_goals import build_goal_prompt


def observation(enemies=()):
    return {"tile_context": {"map_id": 5, "actor_tile": [10, 10], "map_size_tiles": [20, 20],
                             "actor": {"layer": 1, "x_px": 160, "y_px": 160}},
            "enemy_slots": list(enemies)}


class ContextTest(unittest.TestCase):
    def test_heading(self):
        self.assertEqual(heading_of(3, 1), "east")
        self.assertEqual(heading_of(0, -2), "north")
        self.assertIsNone(heading_of(0, 0))

    def test_ground_frontier_and_exits(self):
        cells = {(x, 10): "open" for x in range(10, 15)}      # a corridor east
        cells[(9, 10)] = "blocked"
        brief = ground_brief(cells, [(14, 10, 77), (14, 11, 77), (10, 3, 8)], observation())
        self.assertEqual(brief["east"]["exits"], [77])         # one entry per target
        self.assertEqual(brief["north"]["exits"], [8])
        self.assertEqual(brief["east"]["nearest"], 1)
        self.assertNotIn("west", brief)                        # blocked is no frontier
        self.assertEqual(brief["known_pct"], 2)

    def test_foes_nearest_first_with_record(self):
        db = sqlite3.connect(":memory:")
        db.execute("CREATE TABLE combat_samples(id INTEGER PRIMARY KEY, enemy_id INTEGER, "
                   "damage_dealt INTEGER, damage_taken INTEGER)")
        db.execute("CREATE TABLE reward_ledger(map_id INTEGER, enemy_id INTEGER, hp_lost INTEGER,"
                   " gold_gained INTEGER, score REAL, events INTEGER, last_ts REAL)")
        db.executemany("INSERT INTO combat_samples(enemy_id,damage_dealt,damage_taken) "
                       "VALUES(?,?,?)", [(4, 30, 10), (4, 30, 0)])
        db.execute("INSERT INTO reward_ledger VALUES(5,4,10,40,20.0,2,0)")
        knowledge = EnemyKnowledge(db)
        knowledge.refresh(now=0.0)
        far = {"active": True, "identity": 9, "x_px": 160, "y_px": 0}
        near = {"active": True, "identity": 4, "x_px": 192, "y_px": 160,
                "hp": 5, "max_hp": 10, "hp_plausible": True}
        foes = foe_brief(observation([far, near, {"active": False}]), knowledge, {9})
        self.assertEqual([f["type"] for f in foes], [4, 9])
        self.assertEqual(foes[0]["dir"], "east")
        self.assertEqual(foes[0]["hp_pct"], 50)
        self.assertEqual(foes[0]["seen"]["trade"], 6.0)
        self.assertEqual(foes[0]["seen"]["verdict"], "profitable")
        self.assertTrue(foes[1]["avoid"])
        # New rows are added on the next refresh, not summed again.
        db.execute("INSERT INTO combat_samples(enemy_id,damage_dealt,damage_taken) VALUES(4,0,5)")
        knowledge.refresh(now=1000.0)
        self.assertEqual(knowledge.samples[4], [3, 60, 15])

    def test_prompt_carries_situation(self):
        summary = {"map_id": 5, "situation": {"ground": {"east": {"frontier": 3}},
                                              "foes": [{"type": 4, "tiles": 2.0}]}}
        prompt = build_goal_prompt("x", summary, ["hunt_here"], "hunt_here")
        self.assertIn('"east":{"frontier":3}', prompt)
        self.assertIn('[{"type":4,"tiles":2.0}]', prompt)
        self.assertNotIn("Mapped ground", build_goal_prompt("x", {}, ["hunt_here"], "hunt_here"))

    def test_critic_gets_situation_only_when_judging(self):
        from som_critic import Critic
        critic = Critic("http://unused", journal="/dev/null")
        critic.enabled = True
        judged, calls = [], []
        critic._judge = lambda facts: judged.append(facts)
        def context():
            calls.append(1)
            return {"foes": [{"type": 4}]}
        self.assertTrue(critic.offer(observation(), "wait", now=100.0, context=context))
        critic._pending = False
        self.assertFalse(critic.offer(observation(), "wait", now=101.0, context=context))
        self.assertEqual(len(calls), 1)               # not asked between judgements
        import time
        time.sleep(0.05)
        self.assertEqual(judged[0]["situation"], {"foes": [{"type": 4}]})


if __name__ == "__main__":
    unittest.main()
