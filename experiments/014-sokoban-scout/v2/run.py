"""run.py NAME [-D] [KEY=VALUE...]: plays round.cpp on the 11 development boards, all at once, and writes NAME.jsonl. asan=1 compiles with sanitizers. shuffle=N: N other start layouts a board."""
import json, os, random, subprocess, sys, pathlib
from concurrent.futures import ThreadPoolExecutor
HERE = pathlib.Path(__file__).resolve().parent; sys.path.insert(0, str(HERE.parent)); sys.dont_write_bytecode = True
from boards import *
from sokoban import grid, parts
TMP = ROOT / "scratch/014"
def text(t, seed=0):
    b = engine(t, "sokoban"); wall, loads = grid(b); out = f"{t} {len(wall[0])} {len(wall)} {len(loads)}\n" + "\n".join("".join("#" if v else "." for v in r) for r in wall) + "\n"
    for s, c, q in loads:
        lo = lambda z: (min(x for x, _ in z), min(y for _, y in z)); x0, y0 = lo(c); out += " ".join(map(str, [len(c), x0, y0, *lo(q), *[v for x, y in sorted(c, key=lambda p: (p[1], p[0])) for v in (x - x0, y - y0)]])) + "\n"
    starts = b["fixedStarts"]
    if seed:                                         # four other free tiles of the area where the ants really start
        free = {(x, y) for y, r in enumerate(wall) for x, v in enumerate(r) if not v} - set().union(*[c for _, c, _ in loads]); starts = random.Random(1000 * t + seed).sample(sorted(next(a for a in parts(free) if tuple(starts[0]) in a)), 4)
    return out + "\n".join("%d %d" % tuple(p) for p in starts) + "\n"
def compiled(asan=False):
    exe = TMP / (("round-asan-" if asan else "round-") + sys.argv[1]); flags = ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if asan else ["-O2"]
    subprocess.run(["clang++", "-std=c++17", "-w", *flags, "-I", ROOT / "tests/unit", "-I", ROOT / "src", "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", HERE / "round.cpp", "-o", exe], check=True); return exe
def play(exe, job, env):
    t, s = job
    try: r = subprocess.run([exe], input=text(t, s), text=True, capture_output=True, timeout=float(env.get("limit", 55)), env={**os.environ, **env})
    except subprocess.TimeoutExpired: return {"task": t, "seed": s, "solved": 0, "note": "time"}
    return {"seed": s, **json.loads(r.stdout)} if r.returncode == 0 else {"task": t, "seed": s, "solved": 0, "note": r.stderr[:600] or f"exit {r.returncode}"}
if __name__ == "__main__":
    name, env = sys.argv[1], dict(a.split("=") for a in sys.argv[2:]); exe = compiled("asan" in env); ids = [int(t) for t in env["tasks"].split(",")] if "tasks" in env else SOKOBAN
    for t in ids: allow(t, "sokoban")
    jobs = [(t, s) for t in ids for s in (range(1, int(env["shuffle"]) + 1) if "shuffle" in env else [0])]
    with ThreadPoolExecutor(8) as pool: rows = list(pool.map(lambda j: play(exe, j, env), jobs))
    (HERE / f"{name}.jsonl").write_text("".join(json.dumps(r) + "\n" for r in rows))
    if "shuffle" in env:
        for t in ids: q = [r for r in rows if r["task"] == t]; print(t, "solved", sum(r["solved"] for r in q), "of", len(q), "| refused legs", sum(r.get("refused", 0) for r in q), "| resets", sum(r.get("resets", 0) for r in q), "| most states", max(r.get("states_most", 0) for r in q), "| most bytes", max(r.get("bytes_most", 0) for r in q), "| notes", {r["note"][:80] for r in q if "note" in r})
    else:
        for r in rows: print(" ".join(f"{k}={v}" for k, v in r.items() if k != "seed" and (v or k == "solved")))
    print(sum(r["solved"] for r in rows), "of", len(rows))
