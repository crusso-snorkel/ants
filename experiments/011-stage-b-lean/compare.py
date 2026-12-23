#!/usr/bin/env python3
"""compare.py FIRST COUNT TASKS VARIANT...   the same games with several builds; a variant is a list of defines joined by commas, or '-'"""
import statistics, sys, time, run
first, count, tasks = int(sys.argv[1]), int(sys.argv[2]), [int(t) for t in sys.argv[3].split(",")]; t0 = time.time()
names = {v: run.build(defines=[] if v == "-" else v.split(",")) for v in sys.argv[4:]}
jobs = [(v, t, s) for t in tasks[::-1] for s in range(first, first + count) for v in names]; rows = run.many(jobs, lambda v, t, s: run.play(names[v], t, s))
for v in names:
    q = [r for j, r in zip(jobs, rows) if j[0] == v]
    print(v, "solved", sum(r["solved"] > 0 for r in q), "of", len(q), "first try", sum(r["solved"] > 0 and not r["resets"] for r in q), "mean turns", round(statistics.mean(r["solved"] or 20000 for r in q)), "lost", sum(r.get("lost", 0) for r in q), "wrong", sum(r.get("wrong", 0) for r in q), "trouble", [(r["task"], r["seed"], r["solved"], r.get("trouble") or -r.get("first_reset", 0)) for r in q if r.get("resets") or not r["solved"]])
print(round(time.time() - t0), "s")
