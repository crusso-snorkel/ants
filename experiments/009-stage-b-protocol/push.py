#!/usr/bin/env python3
"""Runs push.cpp: packs of missions made from the whole map, pushed by the committed crew code.

  push.py SEEDS [--first N] [--out FILE] [--sanitize]     starts from where the ants stood when depot.cpp was ready (run.py must have built it)
"""
import argparse, concurrent.futures, json, os, random, subprocess
from boards import *
p = argparse.ArgumentParser(); p.add_argument("seeds", type=int); p.add_argument("--first", type=int, default=0); p.add_argument("--out"); p.add_argument("--sanitize", action="store_true"); p.add_argument("--tasks", default=",".join(map(str, DEV)))
a = p.parse_args()
# The two changes that stage B needs in crew(): a crate that the pack's map does not show stands on a wall of that map,
# and only the last pack ends the puzzle.
main = "\n".join(build.clean(build.inline(ROOT / "src/main.cpp", set()), []))
def swap(s, old, new): assert s.count(old) == 1, old; return s.replace(old, new)
main = swap(main, "(view[v][u] == Object::BlockA) != crateNow[y][x]", "((view[v][u] == Object::BlockA) != crateNow[y][x] && floorAt(x, y))")
main = swap(main, "if (me.turn == p.crates) {\n", "if (me.turn == p.crates && !lastPack) return wait();\nif (me.turn == p.crates) {\n")
(OUT / "push-main.hpp").write_text(main + "\n")
flags = ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if a.sanitize else ["-O2"]
exe = OUT / ("push" + "san" * a.sanitize)
subprocess.run(["clang++", "-std=c++17", "-Wno-unknown-attributes", "-Wno-ignored-attributes", "-Wno-unused-function", *flags, f'-DPATCHED_MAIN="{OUT}/push-main.hpp"',
                "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "-I", ROOT / "tests/unit", HERE / "push.cpp", "-o", exe], check=True)
sim = native("sim.cpp", "push-sim")
def go(job):
    t, seed = job; b = board(t)
    if seed: random.Random(1000 * t + seed).shuffle(b["fixedStarts"])
    r = subprocess.run([sim], input=text(t, b, 14000), text=True, capture_output=True, env={**os.environ, "DUMP": "1"})
    o = json.loads(r.stdout); last = {int(q[2]): (int(q[3]), int(q[4])) for q in (l.split()[:5] for l in r.stderr.splitlines()[-len(b["fixedStarts"]) :])}
    if not o["ready"]: return {"task": t, "seed": seed, "ready": 0, "solved": 0}
    b["fixedStarts"] = [last[i] for i in range(len(last))]
    q = subprocess.run([exe], input=text(t, b, o["ready"]), text=True, capture_output=True)
    if q.returncode: return {"task": t, "seed": seed, "ready": o["ready"], "solved": 0, "crashed": q.returncode, "why": q.stderr[-800:]}
    return {"seed": seed, "ready": o["ready"], **json.loads(q.stdout)}
jobs = [(int(t), s) for s in range(a.first, a.first + a.seeds) for t in a.tasks.split(",")]
with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as pool: rows = list(pool.map(go, jobs[::-1]))[::-1]
if a.out: (HERE / a.out).write_text("".join(json.dumps(r) + "\n" for r in rows))
for t in sorted({r["task"] for r in rows}):
    q = [r for r in rows if r["task"] == t]; k = [r for r in q if r["solved"]]
    print(f"maze {t}: pushed home {len(k)}/{len(q)}, push turns {sorted(r['push_turns'] for r in k)}, map + push {max((r['ready'] + r['push_turns'] for r in k), default=0)} at most, bytes {max((r['peak_bytes'] for r in k), default=0)}, "
          f"packs {sorted(len(r.get('packs', [])) for r in q)}, crates {[p['crates'] for p in q[0].get('packs', [])]}, bits {[p['with_state'] for p in q[0].get('packs', [])]}, steps to the next pack {max([p['carrier_steps'] for r in q for p in r.get('packs', [])], default=0)} at most")
    for r in q:
        if not r["solved"]: print("   failed", {k: v for k, v in r.items() if k != "packs"})
