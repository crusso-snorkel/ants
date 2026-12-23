#!/usr/bin/env python3
"""Plays depot.cpp natively on development mazes and checks every turn against the real board. No engine needed.

  run.py SEEDS [-DTEST_LOST=600 ...] [--sanitize] [--tasks 12,13] [--out FILE]

Seed 0 is the board as it is. Other seeds hand the same start tiles to other ant IDs, which moves home, the depot and all
meetings. A game passes if the map is complete, rebuilt and planned, and nothing was lost, wrong or over the limit.
"""
import argparse, concurrent.futures, json, os, random, subprocess, sys, time
from boards import *
p = argparse.ArgumentParser(); p.add_argument("seeds", type=int); p.add_argument("-D", action="append", default=[]); p.add_argument("--sanitize", action="store_true")
p.add_argument("--tasks", default=",".join(map(str, DEV))); p.add_argument("--turns", type=int, default=14000); p.add_argument("--out"); p.add_argument("--first", type=int, default=0)
a = p.parse_args(); began = time.time()
flags = ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if a.sanitize else ["-O3", "-march=native"]
exe = native("sim.cpp", "run" + "".join(a.D).replace("=", "") + "san" * a.sanitize, defines=a.D, flags=flags)
halted = any("LOST" in d for d in a.D)
def go(job):
    t, seed = job; b = board(t)
    if seed: random.Random(1000 * t + seed).shuffle(b["fixedStarts"])
    r = subprocess.run([exe], input=text(t, b, a.turns), text=True, capture_output=True)
    if r.returncode: return {"task": t, "seed": seed, "crashed": r.stderr[-1500:], "ok": False}
    o = {"seed": seed, **json.loads(r.stdout)}
    whole = o["map_complete"] if halted else o["ready"] and o["plan_ok"] == 1   # a halted ant is never "in"
    o["ok"] = bool(whole and not (o["lost"] or o["wrong"] or o["overflow"]))
    return o
jobs = [(int(t), s) for s in range(a.first, a.first + a.seeds) for t in a.tasks.split(",")]
with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as pool: rows = list(pool.map(go, jobs[::-1]))[::-1]
if a.out: (HERE / a.out).write_text("".join(json.dumps(r) + "\n" for r in rows))
for t in sorted({r["task"] for r in rows}):
    q = [r for r in rows if r["task"] == t]; done = sorted(r["map_complete"] if halted else r["ready"] for r in q if r["ok"])
    g = lambda k: max((r.get(k, 0) for r in q), default=0)
    print(f"maze {t}: {len(done)}/{len(q)} ok, turns {done[:1]}..{done[-1:]} median {done[len(done) // 2] if done else None}, holders {g('holders')}, bytes {g('peak_bytes')}, lost {g('lost')}, wrong {g('wrong')}, "
          f"overflow {g('overflow')}, shed {g('shed')}, seated plan {sum(r.get('plan_seated') == 1 for r in q)}/{len(q)}, push turns {g('push_turns')}, slowest {g('slowest_ms'):.0f} ms; failed seeds {[r['seed'] for r in q if not r['ok']]}")
    for r in q:
        if "crashed" in r: print(r["seed"], r["crashed"])
print(f"{' '.join(a.D) or 'plain'}: {sum(r['ok'] for r in rows)}/{len(rows)} in {time.time() - began:.0f} s")
