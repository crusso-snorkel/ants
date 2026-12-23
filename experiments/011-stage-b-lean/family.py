#!/usr/bin/env python3
"""family.py FAMILY [--every N] [--turns N]: do development boards of another family play exactly as with the committed solver? Natively, as 010/family.py."""
import json, os, subprocess, sys
import run, boards
from run import OUT, ROOT
a = sys.argv; family = a[1]; every = int(a[a.index("--every") + 1]) if "--every" in a else 1; turns = int(a[a.index("--turns") + 1]) if "--turns" in a else 9000
split = json.loads((ROOT / "experiments/splits.json").read_text())["families"][family]
def text(t):
    assert t in split["development"] and t not in split["held_out"]
    b = json.loads((ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{t:03}.json").read_text())
    if "map" not in b:
        xs, ys = zip(*b["fixedStarts"]); b = {**b, "map": ["." * (max(xs) + 12)] * (max(ys) + 12), "blocks": [], "targets": []}
    if family == "piano": b = {**b, "blocks": [], "targets": []}
    return boards.text(t, b, turns)
names = run.build(ROOT / "src", name="famA"), run.build(name="famB")
def go(t):
    q = text(t); r = [json.loads(subprocess.run([OUT / p], input=q, text=True, capture_output=True, env={**os.environ, "HASH": "1"}, check=True).stdout) for p in names]
    return t, r[0]["actions"] == r[1]["actions"], r[1]["switched"], r[1]["invalid"], max(x["peak_bytes"] for x in r)
rows = run.many([(t,) for t in split["development"][::every]], go)
print(family, len(rows), "boards, same actions", sum(r[1] for r in rows), "switched", sum(r[2] > 0 for r in rows), "invalid", sum(r[3] for r in rows), "peak bytes", max(r[4] for r in rows), "differ", [r[0] for r in rows if not r[1]])
