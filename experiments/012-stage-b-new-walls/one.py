#!/usr/bin/env python3
"""one.py BOARDS NUMBER EVERY [--source DIR] [--name N] [--seed S] [--turns T]: one traced game on a made-up board, trace to build/012/trace-NUMBER.txt"""
import argparse, json, random, subprocess
import run, boards
p = argparse.ArgumentParser(); p.add_argument("boards"); p.add_argument("number", type=int); p.add_argument("every"); p.add_argument("--source", default=run.HERE / "solver"); p.add_argument("--name", default="p"); p.add_argument("--seed", type=int, default=0); p.add_argument("--turns", type=int, default=20000)
a = p.parse_args(); run.build(a.source, name=a.name); b = next(b for b in map(json.loads, open(a.boards)) if b["name"] == a.number)
if a.seed: b["fixedStarts"] = random.Random(a.seed).sample(b["fixedStarts"], len(b["fixedStarts"]))
r = subprocess.run([run.OUT / a.name, a.every], input=boards.text(a.number, b, a.turns), text=True, capture_output=True); (run.OUT / f"trace-{a.number}.txt").write_text(r.stderr); j = json.loads(r.stdout)
print(a.number, "solved", j["solved"], "home", j["crates_home"], j["crates"]); [print("  ", json.dumps(x).replace('"', '')) for x in j["attempts"]]
