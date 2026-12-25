"""The content tool of the world (tools/som_world.py): the shipped data is right,
what comes out goes in again, and wrong data is refused and changes nothing."""
import csv, json, os, shutil, subprocess, sys, tempfile, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class World(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory(); self.data = Path(self.dir.name) / "world"; shutil.copytree(ROOT / "assets/world", self.data)
        self.addCleanup(self.dir.cleanup)

    def run_tool(self, *args, ok=True):
        p = subprocess.run([sys.executable, str(ROOT / "tools/som_world.py"), *map(str, args)], capture_output=True, text=True, env={**os.environ, "SOM_WORLD_DATA": str(self.data)})
        self.assertEqual(p.returncode == 0, ok, p.stdout + p.stderr); return p.stdout + p.stderr

    def texts(self): return {p.name: json.loads(p.read_text()) for p in (self.data / "characters").glob("*.json")}

    def change(self, name, how):
        p = self.data / name; v = json.loads(p.read_text()); how(v); p.write_text(json.dumps(v))

    def test_shipped(self):
        self.assertIn("no errors", self.run_tool("validate")); self.run_tool("compile", "--check")
        towns = self.texts(); self.assertGreaterEqual(sum(map(len, towns.values())), 100); self.assertGreaterEqual(len(towns), 10)
        jobs = {f["occupation"] for f in towns["potos.json"]}
        for j in "innkeeper cook blacksmith guard courier scholar fisherman".split(): self.assertIn(j, jobs)

    def test_csv_round_trip(self):
        sheet = self.data / "all.csv"; before = self.texts(); self.run_tool("export", sheet); self.run_tool("import", sheet)
        self.assertEqual(before, self.texts())

    def test_bulk_edit(self):
        sheet = self.data / "all.csv"; self.run_tool("export", sheet); rows = list(csv.DictReader(open(sheet, newline="")))
        rows[0]["past"] = "Zebedee was my uncle."
        with open(sheet, "w", newline="") as f: c = csv.DictWriter(f, rows[0].keys()); c.writeheader(); c.writerows(rows)
        self.run_tool("import", sheet); self.assertIn("Zebedee", json.dumps(self.texts()))
        pack = self.data / "new.pack"; self.run_tool("compile", "-o", pack); self.assertIn("Zebedee", pack.read_text())

    def test_refused(self):
        sheet = self.data / "all.csv"; before = self.texts(); self.run_tool("export", sheet); rows = list(csv.DictReader(open(sheet, newline="")))
        for field, wrong in (("occupation", "astronaut"), ("home", "nowhere"), ("name", "R2D2")):
            bad = [dict(r) for r in rows]; bad[3][field] = wrong
            with open(sheet, "w", newline="") as f: c = csv.DictWriter(f, rows[0].keys()); c.writeheader(); c.writerows(bad)
            self.assertIn("nothing was changed", self.run_tool("import", sheet, ok=False)); self.assertEqual(before, self.texts(), field)

    def test_lonely_map(self):
        def slip(v):
            towns = v["settlements"] if isinstance(v, dict) else v
            next(q for q in towns[0]["places"] if not q.get("native"))["map"] = 400
        self.change("settlements/settlements.json", slip); self.assertIn("is the map right?", self.run_tool("validate", ok=False))

    def test_dead_answer(self):
        def slip(v):
            nodes = v["nodes"] if isinstance(v, dict) else v
            n = next(n for n in nodes if n.get("choices")); n["choices"][1]["next"] = "no.such.node"
        self.change("dialogue/work.json", slip); self.run_tool("validate", ok=False)


if __name__ == "__main__": unittest.main()
