#!/usr/bin/env python3
"""paint.py: an ant gets lost on turn 50, before anyone knows what kind of board it is (Piano and ARC development boards without what tells them
from a maze). It must never paint: paint is part of the answer there. A maze is the counter-example, where it has to. v3 beside this build."""
import json, run, boards
split = json.loads((run.ROOT / "experiments/splits.json").read_text())["families"]
def board(t):
    b = json.loads((run.ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{t:03}.json").read_text())
    if "map" not in b:
        xs, ys = zip(*b["fixedStarts"]); b = {**b, "map": ["." * (max(xs) + 12)] * (max(ys) + 12)}
    return {**b, "blocks": [], "targets": []}
jobs = [(f, t) for f in ("piano", "arc1", "arc2") for t in split[f]["development"][::1 if f == "piano" else 12]]
for source in (run.HERE.parent / "011-stage-b-lean/solver", run.HERE / "solver"):
    name = run.build(source, ["TEST_CONFLICT=50"], name="paint" + source.parent.name[:3])
    rows = run.many(jobs, lambda f, t: (f, run.started(name, t, board(t), 0, 2000, ("QUIET=0",))))
    for f in ("piano", "arc1", "arc2"): q = [r for g, r in rows if g == f]; print(source.parent.name, f, len(q), "boards, painted on", sum(r["paints"] > 0 for r in q), "paints", sum(r["paints"] for r in q))
    m = run.play(name, 8, 0); print(source.parent.name, "maze 8 paints", m["paints"], "solved", m["solved"])
