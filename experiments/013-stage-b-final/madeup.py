#!/usr/bin/env python3
"""madeup.py: writes made-up mazes to build/013/madeup-*.jsonl with the generator of tests/check_solver.py. Walls that no development maze has."""
import json, random, sys
import run
sys.path.insert(0, str(run.ROOT / "tests"))
import check_solver
KINDS = {"small": (30, dict(cells=4)), "odd2": (24, dict(cells=6, loads=2, odd=True, pitch=9)), "big3": (16, dict(cells=9, loads=3, odd=True, pitch=9)),
         "rough4": (16, dict(cells=10, loads=4, odd=True, pitch=9, rough=0.05)), "big5": (10, dict(cells=11, loads=5, odd=True, pitch=9)), "wide5": (10, dict(cells=9, loads=5, odd=True, pitch=11, rough=0.08))}
def one(k):
    n, o = KINDS[k]; rng = random.Random(7); out = []
    for i in range(n): b = check_solver.make_maze(rng, **o); out.append({**b, "name": 1000 * (1 + list(KINDS).index(k)) + i})
    (run.OUT / f"madeup-{k}.jsonl").write_text("".join(json.dumps(b) + "\n" for b in out)); return k, n, len(out[0]["map"]), out[0]["antCount"]
if __name__ == "__main__":
    print(*map(one, sys.argv[1:] or KINDS))
