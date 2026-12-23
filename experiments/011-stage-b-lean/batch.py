#!/usr/bin/env python3
"""batch.py [--env K=V] [-DNAME=V] TASK:SEED[,SEED|A-B]...   chosen games, one line each"""
import sys, time, run
d = [a[2:] for a in sys.argv[1:] if a.startswith("-D")]; e = [a[2:] for a in sys.argv[1:] if a.startswith("-e")]; jobs = []
for a in sys.argv[1:]:
    if a[0] == "-": continue
    t, ss = a.split(":")
    for s in ss.split(","):
        lo, _, hi = s.partition("-"); jobs += [(int(t), q) for q in range(int(lo), int(hi or lo) + 1)]
n = run.build(defines=d); t0 = time.time(); rows = run.many(jobs, lambda t, s: run.play(n, t, s, 20000, e))
for r in rows: print(r["task"], r["seed"], "solved", r["solved"], {k: r[k] for k in ("ready", "pushing", "packs", "resets", "first_reset", "trouble", "votes", "best_vote", "aborts", "failed", "crates_home", "lost", "wrong", "slowest_ms", "crashed") if r.get(k)})
print(sum(r["solved"] > 0 for r in rows), "of", len(rows), "in", round(time.time() - t0), "s")
