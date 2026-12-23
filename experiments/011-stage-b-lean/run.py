#!/usr/bin/env python3
"""Plays the prototype natively from the first turn to done().

  run.py SEEDS [--first N] [--tasks 12,13] [-DNAME=V] [--env RESET_AT=1500] [--source DIR] [--sanitize] [--turns N] [--out FILE] [--boards FILE]

Seed 0 is the board as it is; other seeds give the same start tiles to other ant IDs. Refuses held-out tasks. --source ../../src plays stage A.
--boards: made-up boards, one JSON object a line with name, map, blocks, targets and fixedStarts.
"""
import argparse, concurrent.futures, json, os, pathlib, random, subprocess, sys, time
import minify
from minify import HERE, ROOT, OUT, CPP
sys.path.insert(0, str(ROOT / "experiments/009-stage-b-protocol"))
import boards
def build(source=HERE / "solver", defines=(), sanitize=False, name=None):
    source = pathlib.Path(source); depot = (source / "depot.hpp").exists()
    name = name or "p" + "".join(defines).replace("=", "") + ("" if depot else "A") + ("san" if sanitize else ""); OUT.mkdir(parents=True, exist_ok=True)
    s = minify.plain(source, defines); a = "inline Action giveUp() { me.abort = 1; return wait(); }\n"; assert s.count(a) == 1
    s = s.replace(a, a + "static int abortLine;\n#define giveUp() (abortLine = __LINE__, giveUp())\n"); (OUT / f"{name}.hpp").write_text(s)
    flags = ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if sanitize else ["-O3", "-march=native"]
    subprocess.run(["clang++", "-std=c++17", "-w", "-ferror-limit=2", *flags, *(["-DWITH_DEPOT"] if depot else []), f'-DPROGRAM="{OUT}/{name}.hpp"', "-I", CPP, "-I", ROOT / "tests/unit", HERE / "sim.cpp", "-o", OUT / name]).returncode and sys.exit("does not compile")
    return name
def play(name, t, s, turns=20000, env=()):
    b = boards.board(t)
    if s: random.Random(1000 * t + s).shuffle(b["fixedStarts"])
    return started(name, t, b, s, turns, env)
def started(name, t, b, s, turns, env):
    r = subprocess.run([OUT / name], input=boards.text(t, b, turns), text=True, capture_output=True, env={**os.environ, "HASH": "1", **dict(e.split("=") for e in env)})
    return {"seed": s, **(json.loads(r.stdout) if r.returncode == 0 else {"task": t, "solved": 0, "crashed": r.stderr[-1500:]})}
def many(jobs, f): 
    with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as pool: return list(pool.map(lambda j: f(*j), jobs))
def report(rows, quiet=False):
    for t in sorted({r["task"] for r in rows}):
        q = [r for r in rows if r["task"] == t]; k = sorted(r["solved"] for r in q if r["solved"]); g = lambda f: max((r.get(f, 0) for r in q), default=0)
        print(f"maze {t}: solved {len(k)}/{len(q)}, turns {k[:1]}..{k[-1:]} median {k[len(k) // 2] if k else None}, packs {g('packs')}, holders {g('holders')}, resets {sum(r.get('resets', 0) for r in q)}, aborts {sum(r.get('aborts', 0) > 0 for r in q)}, early {sum(r.get('early_done', 0) > 0 for r in q)}, desync {g('desync')}, lost {g('lost')}, wrong {g('wrong')}, invalid {g('invalid')}, bytes {g('peak_bytes')}, slowest {g('slowest_ms')} ms")
        if not quiet:
            for r in q:
                if not r["solved"] or r.get("lost") or r.get("wrong"): print("   ", {f: v for f, v in r.items() if v and f not in ("task", "hash", "actions", "mean_ms", "invalid", "misplaced")})
if __name__ == "__main__":
    p = argparse.ArgumentParser(); p.add_argument("seeds", type=int); p.add_argument("--first", type=int, default=0); p.add_argument("--tasks", default="12"); p.add_argument("-D", action="append", default=[])
    p.add_argument("--env", action="append", default=[]); p.add_argument("--source", default=HERE / "solver"); p.add_argument("--sanitize", action="store_true"); p.add_argument("--turns", type=int, default=20000); p.add_argument("--out"); p.add_argument("--quiet", action="store_true"); p.add_argument("--boards")
    a = p.parse_args(); began = time.time(); name = build(a.source, a.D, a.sanitize)
    if a.boards:
        made = [json.loads(l) for l in open(a.boards)]; rows = many([(b, s) for b in made for s in range(a.first, a.first + a.seeds)], lambda b, s: started(name, b["name"], {**b, "fixedStarts": random.Random(s).sample(b["fixedStarts"], len(b["fixedStarts"])) if s else b["fixedStarts"]}, s, a.turns, a.env))
    else: rows = many([(int(t), s) for s in reversed(range(a.first, a.first + a.seeds)) for t in reversed(a.tasks.split(","))], lambda t, s: play(name, t, s, a.turns, a.env))[::-1]
    if a.out: (HERE / a.out).write_text("".join(json.dumps(r) + "\n" for r in rows))
    report(rows, a.quiet); print(f"{sum(r['solved'] > 0 for r in rows)}/{len(rows)} in {time.time() - began:.0f} s")
