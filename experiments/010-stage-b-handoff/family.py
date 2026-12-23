#!/usr/bin/env python3
"""Do development boards of the other families play exactly as with stage A, and does nobody ever enter the depot?

  family.py FAMILY [--every N]     natively; crates that are not maze crates and ARC tiles are left out or stay put, which
                                   only makes it harder to tell the family. run.py must have built pA and pnofix first.
"""
import concurrent.futures, json, os, pathlib, random, subprocess, sys
import proto, boards, replay
from proto import OUT, ROOT
family = sys.argv[1]; every = int(sys.argv[3]) if len(sys.argv) > 3 else 1
split = json.loads((ROOT / "experiments/splits.json").read_text())["families"][family]
def text(t):
    assert t in split["development"] and t not in split["held_out"]
    b = json.loads((ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{t:03}.json").read_text())
    if "map" not in b:                              # ARC: an open floor as large as its starts need, no walls known
        xs, ys = zip(*b["fixedStarts"]); b = {**b, "map": ["." * (max(xs) + 12)] * (max(ys) + 12)}
    if family == "piano": b = {**b, "blocks": [], "targets": []}
    return boards.text(t, b, 9000)
def go(t):
    q = text(t); r = [json.loads(subprocess.run([OUT / p], input=q, text=True, capture_output=True, env={**os.environ, "HASH": "1"}, check=True).stdout) for p in ("pA", "pnofix")]
    return t, r[0]["hash"] == r[1]["hash"], r[1]["switched"], r[1]["invalid"], max(x["peak_bytes"] for x in r)
with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as pool: rows = list(pool.map(go, split["development"][::every]))
print(family, len(rows), "boards, same play", sum(r[1] for r in rows), "switched", sum(r[2] > 0 for r in rows), "invalid", sum(r[3] for r in rows), "peak bytes", max(r[4] for r in rows), "differ", [r[0] for r in rows if not r[1]])
