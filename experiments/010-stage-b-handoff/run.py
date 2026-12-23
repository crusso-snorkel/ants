#!/usr/bin/env python3
"""Plays the prototype natively from the first turn to done().

  run.py SEEDS [--first N] [--tasks 12,13] [-DNAME=V] [--env RESET_AT=1500] [--stage-a | --no-fix] [--sanitize] [--turns N] [--out FILE]

Seed 0 is the board as it is; other seeds give the same start tiles to other ant IDs. Refuses held-out tasks.
"""
import argparse, concurrent.futures, json, os, random, subprocess, sys, time
import proto
from proto import HERE, ROOT, OUT
import boards, replay
p = argparse.ArgumentParser(); p.add_argument("seeds", type=int); p.add_argument("--first", type=int, default=0); p.add_argument("--tasks", default="12"); p.add_argument("-D", action="append", default=[])
p.add_argument("--env", action="append", default=[]); p.add_argument("--stage-a", action="store_true"); p.add_argument("--no-fix", action="store_true"); p.add_argument("--sanitize", action="store_true"); p.add_argument("--turns", type=int, default=20000); p.add_argument("--out"); p.add_argument("--quiet", action="store_true")
if __name__ == "__main__":
    a = p.parse_args(); began = time.time()
    name = "p" + "".join(a.D).replace("=", "") + ("A" if a.stage_a else "") + ("nofix" if a.no_fix else "") + ("san" if a.sanitize else ""); OUT.mkdir(parents=True, exist_ok=True)
    (OUT / f"{name}.hpp").write_text(proto.program(a.D, not a.no_fix, not a.stage_a, a.stage_a))
    flags = ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if a.sanitize else ["-O3", "-march=native"]
    subprocess.run(["clang++", "-std=c++17", "-w", *flags, *([] if a.stage_a else ["-DWITH_DEPOT"]), f'-DPROGRAM="{OUT}/{name}.hpp"', "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "-I", ROOT / "tests/unit", HERE / "sim.cpp", "-o", OUT / name], check=True)
    def go(job):
        t, s = job; b = boards.board(t)
        if s: random.Random(1000 * t + s).shuffle(b["fixedStarts"])
        r = subprocess.run([OUT / name], input=boards.text(t, b, a.turns), text=True, capture_output=True, env={**os.environ, **dict(e.split("=") for e in a.env)})
        return {"seed": s, **(json.loads(r.stdout) if r.returncode == 0 else {"task": t, "solved": 0, "crashed": r.stderr[-1200:]})}
    jobs = [(int(t), s) for s in range(a.first, a.first + a.seeds) for t in a.tasks.split(",")]
    with concurrent.futures.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as pool: rows = list(pool.map(go, jobs[::-1]))[::-1]
    if a.out: (HERE / a.out).write_text("".join(json.dumps(r) + "\n" for r in rows))
    for t in sorted({r["task"] for r in rows}):
        q = [r for r in rows if r["task"] == t]; k = sorted(r["solved"] for r in q if r["solved"]); g = lambda f: max((r.get(f, 0) for r in q), default=0)
        print(f"maze {t}: solved {len(k)}/{len(q)}, turns {k[:1]}..{k[-1:]} median {k[len(k) // 2] if k else None}, packs {g('packs')}, holders {g('holders')}, resets {sum(r.get('resets', 0) for r in q)}, aborts {sum(r.get('aborts', 0) > 0 for r in q)}, early {sum(r.get('early_done', 0) > 0 for r in q)}, lost {g('lost')}, wrong {g('wrong')}, invalid {g('invalid')}, bytes {g('peak_bytes')}, slowest {g('slowest_ms')} ms")
        if not a.quiet:
            for r in q:
                if not r["solved"]: print("   ", {f: v for f, v in r.items() if v and f not in ("task", "hash", "mean_ms")})
    print(f"{sum(r['solved'] > 0 for r in rows)}/{len(rows)} in {time.time() - began:.0f} s")
