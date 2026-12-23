"""Runs solve.cpp on the development boards, and lists what no ant can see before a crate has moved. Writes feasible.jsonl and unseen.jsonl."""
import json, subprocess, sys
from boards import *
from sokoban import grid, parts
exe = ROOT / "scratch/014/solve"
if __name__ == "__main__": subprocess.run(["clang++", "-std=c++17", "-O2", "-w", "solve.cpp", "-o", exe], check=True)
CONFIGS = ((1, 0, 250000), (3, 20, 250000), (8, 20, 250000), (20, 60, 250000))
def text(t, config):
    b = engine(t, "sokoban"); wall, loads = grid(b); kinds = []
    out = f"{t} {len(wall[0])} {len(wall)} {len(loads)} %d %d %d\n" % config + "\n".join("".join("#" if v else "." for v in r) for r in wall) + "\n"
    for s, c, q in loads:
        if s not in kinds: kinds.append(s)
        cells = [(x, y) for y, r in enumerate(s) for x, v in enumerate(r) if v == "#"]; at = lambda z: (min(x for x, _ in z), min(y for _, y in z))
        out += " ".join(map(str, [kinds.index(s), len(cells), *at(c), *at(q), *[v for p in cells for v in p]])) + "\n"
    return out + "%d %d\n" % tuple(b["fixedStarts"][0])
def unseen(t):
    b = engine(t, "sokoban"); wall, loads = grid(b)
    floor = {(x, y) for y, r in enumerate(wall) for x, v in enumerate(r) if not v}; crates = set().union(*[c for _, c, _ in loads]); goals = set().union(*[q for _, _, q in loads])
    area = set(next(a for a in parts(floor - crates) if tuple(b["fixedStarts"][0]) in a)); seen = {(x + u, y + v) for x, y in area for u in range(-2, 3) for v in range(-2, 3)}
    return {"task": t, "floor_unseen": len(floor - seen - crates), "floor_unreachable": len(floor - crates - area), "goal_unseen": len(goals - seen - crates), "crate_unseen": len(crates - seen), "goal_under_crate": len(goals & crates)}
def go(job):
    t, c = job
    try: r = subprocess.run([exe], input=text(t, c), text=True, capture_output=True, timeout=50); return r.stdout or json.dumps({"task": str(t), "weight": c[0], "solved": False, "note": f"exit {r.returncode}"}) + "\n"
    except subprocess.TimeoutExpired: return json.dumps({"task": str(t), "weight": c[0], "solved": False, "note": "50 seconds"}) + "\n"
if __name__ == "__main__":
    from concurrent.futures import ThreadPoolExecutor
    open("unseen.jsonl", "w").writelines(json.dumps(unseen(t)) + "\n" for t in SOKOBAN)
    with ThreadPoolExecutor(6) as pool: lines = list(pool.map(go, [(t, c) for c in CONFIGS for t in SOKOBAN]))
    open("feasible.jsonl", "w").writelines(lines)
    for l in lines: r = json.loads(l); print({k: v for k, v in r.items() if k not in ("to", "order", "each_leg")})
