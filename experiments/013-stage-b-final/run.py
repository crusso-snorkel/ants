#!/usr/bin/env python3
"""Plays the prototype natively from the first turn to done().

  run.py SEEDS [--first N] [--tasks 12,13] [-DNAME=V] [--env RESET_AT=1500] [--source DIR] [--sanitize] [--turns N] [--out FILE] [--boards FILE]

Seed 0 is the board as it is; other seeds give the same start tiles to other ant IDs. Refuses held-out tasks. A game that stands still for 4000 turns ends as unsolved; --full plays all turns (for the final build). --source ../../src plays stage A.
--boards: made-up boards, one JSON object a line with name, map, blocks, targets and fixedStarts.
"""
import argparse, concurrent.futures, json, os, pathlib, random, re, subprocess, sys, threading, time
import minify
from minify import HERE, ROOT, OUT, CPP
sys.path.insert(0, str(ROOT / "experiments/009-stage-b-protocol"))
import boards
def build(source=HERE / "solver", defines=(), sanitize=False, name=None, short=False):
    """short: the minified program plays every turn too, in the same binary, and must do and remember the same"""
    source = pathlib.Path(source); depot = (source / "depot.hpp").exists()
    name = name or "p" + "".join(defines).replace("=", "") + ("" if depot else "A") + ("san" if sanitize else ""); OUT.mkdir(parents=True, exist_ok=True)
    s = minify.plain(source, [*defines, *(["TEST_REPORT"] if depot else [])]); a = "inline Action giveUp() { me.abort = 1; return wait(); }\n"; assert s.count(a) == 1
    s = s.replace(a, a + "static int abortLine;\n#define giveUp() (abortLine = __LINE__, giveUp())\n"); (OUT / f"{name}.hpp").write_text(s)
    more = []
    if short:
        text = minify.shorten(source, defines)[0]; n = minify.shorten.names; g = lambda s: re.sub(r"[A-Za-z_]\w*", lambda m: n.get(m[0], m[0]), s); (OUT / f"{name}-short.hpp").write_text(text)
        (OUT / f"{name}-fresh.hpp").write_text("void fresh() { " + g("me = State{}; opened = changed = moved = false; baseX = baseY = nears = 0; wipe(grid);" + (" ex = Extra{};" if depot else "")) + " }\n")
        more = [f'-DSHORT="{OUT}/{name}-short.hpp"', f'-DSHORT_FRESH="{OUT}/{name}-fresh.hpp"']
    flags = [os.environ.get("SAN_O", "-O1"), "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if sanitize else ["-O3", "-march=native"]
    subprocess.run(["clang++", "-std=c++17", "-w", "-ferror-limit=2", *flags, *more, *(["-DWITH_DEPOT"] if depot else []), f'-DPROGRAM="{OUT}/{name}.hpp"', "-I", CPP, "-I", ROOT / "tests/unit", HERE / "sim.cpp", "-o", OUT / name]).returncode and sys.exit("does not compile")
    return name
def play(name, t, s, turns=20000, env=()):
    b = boards.board(t)
    if s: random.Random(1000 * t + s).shuffle(b["fixedStarts"])
    return started(name, t, b, s, turns, env)
def started(name, t, b, s, turns, env):
    r = subprocess.run([OUT / name], input=boards.text(t, b, turns), text=True, capture_output=True, env={"QUIET": "4000", **os.environ, "HASH": "1", **dict(e.split("=") for e in env)})
    return {"seed": s, **(json.loads(r.stdout) if r.returncode == 0 else {"task": t, "solved": 0, "crashed": r.stderr[-1500:]})}
def many(jobs, f, out=None):                       # every finished game goes to out at once
    lock = threading.Lock(); o = open(out, "w") if out else None
    def go(j):
        r = f(*j)
        if o:
            with lock: o.write(json.dumps(r) + "\n"); o.flush()
        return r
    with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as pool: return list(pool.map(go, jobs))
def report(rows, quiet=False):
    for t in sorted({r["task"] for r in rows}):
        q = [r for r in rows if r["task"] == t]; k = sorted(r["solved"] for r in q if r["solved"]); g = lambda f: max((r.get(f, 0) for r in q), default=0)
        print(f"maze {t}: solved {len(k)}/{len(q)}, turns {k[:1]}..{k[-1:]} median {k[len(k) // 2] if k else None}, packs {g('packs')}, holders {g('holders')}, resets {sum(r.get('resets', 0) for r in q)}, aborts {sum(r.get('aborts', 0) > 0 for r in q)}, early {sum(r.get('early_done', 0) > 0 for r in q)}, desync {g('desync')}, lost {g('lost')}, wrong {g('wrong')}, invalid {g('invalid')}, bytes {g('peak_bytes')}, slowest {g('slowest_ms')} ms")
        if not quiet:
            for r in q:
                if not r["solved"] or r.get("lost") or r.get("wrong"): print("   ", {f: v for f, v in r.items() if v and f not in ("task", "hash", "actions", "mean_ms", "invalid")})
if __name__ == "__main__":
    p = argparse.ArgumentParser(); p.add_argument("seeds", type=int); p.add_argument("--first", type=int, default=0); p.add_argument("--tasks", default="12"); p.add_argument("-D", action="append", default=[])
    p.add_argument("--env", action="append", default=[]); p.add_argument("--source", default=HERE / "solver"); p.add_argument("--sanitize", action="store_true"); p.add_argument("--turns", type=int, default=20000); p.add_argument("--out"); p.add_argument("--quiet", action="store_true"); p.add_argument("--boards"); p.add_argument("--name"); p.add_argument("--full", action="store_true"); p.add_argument("--short", action="store_true")
    a = p.parse_args(); a.env += ["QUIET=0"] if a.full else []; began = time.time(); name = build(a.source, a.D, a.sanitize, a.name, a.short)
    if a.boards:
        made = [json.loads(l) for l in open(a.boards)]; rows = many([(b, s) for b in made for s in range(a.first, a.first + a.seeds)], lambda b, s: started(name, b["name"], {**b, "fixedStarts": random.Random(s).sample(b["fixedStarts"], len(b["fixedStarts"])) if s else b["fixedStarts"]}, s, a.turns, a.env), a.out and HERE / a.out)
    else: rows = many([(int(t), s) for s in reversed(range(a.first, a.first + a.seeds)) for t in reversed(a.tasks.split(","))], lambda t, s: play(name, t, s, a.turns, a.env), a.out and HERE / a.out)[::-1]
    report(rows, a.quiet); print(f"{sum(r['solved'] > 0 for r in rows)}/{len(rows)} in {time.time() - began:.0f} s")
