#!/usr/bin/env python3
"""Compares replays of depot.cpp in the real engine (tools/run_tasks.py --replay DIR) with the native game, frame by frame.

  engine.py REPLAY.json...      the task number is the last part of the file name
"""
import concurrent.futures, json, os, pathlib, subprocess, sys
from boards import *
exe = native("sim.cpp", "engine-sim")
def go(f):
    t = int(pathlib.Path(f).stem.split("-")[-1]); b = board(t); run = json.loads(pathlib.Path(f).read_text()); frames = run["frames"]
    turns = frames[-1].get("turn", len(frames) - 1)
    r = subprocess.run([exe], input=text(t, b, turns), text=True, capture_output=True, env={**os.environ, "DUMP": "1"})
    sim = {}
    for l in r.stderr.splitlines():
        if l.startswith("dump"):
            q = l.split(); sim[int(q[1]), int(q[2])] = (int(q[3]), int(q[4]), {k: int(v) for k, v in (x.split("=") for x in q[5:])})
    same = differ = peak = 0; first = None
    o = json.loads(r.stdout)
    for n, fr in enumerate(frames[1:], 1):
        T = fr.get("turn", n)
        if T > o["ended"]: break                      # the native game stops when the map is ready
        for i, (p, m) in enumerate(zip(fr["players"], fr["memory"])):
            peak = max(peak, replay.size(m)); x, y = (p["x"], p["y"]) if isinstance(p, dict) else p[:2]
            if sim.get((T, i)) == (x, y, m): same += 1
            else: differ += 1; first = first or (T, i)
    return {"task": t, "turns": turns, "states_same": same, "states_differ": differ, "first_difference": first, "engine_peak_bytes": peak, **{k: o[k] for k in ("map_complete", "ready", "plan_ok", "holders", "kept_tiles", "lost", "wrong", "peak_bytes")}}
with concurrent.futures.ThreadPoolExecutor(2) as p: rows = list(p.map(go, sys.argv[1:]))
for r in sorted(rows, key=lambda r: r["task"]): print(json.dumps(r))
