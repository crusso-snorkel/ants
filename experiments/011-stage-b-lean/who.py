#!/usr/bin/env python3
"""who.py [TURNS]: for every unsolved game in results/votes-*.jsonl, plays it again with a trace and tells which ants withheld their votes, how often, and where they stood"""
import collections, glob, json, os, re, subprocess, sys, random, run, boards
turns = int(sys.argv[1]) if len(sys.argv) > 1 else 12000
rows = [r for f in sorted(glob.glob(str(run.HERE / "results/votes-*.jsonl"))) for r in map(json.loads, open(f)) if not r["solved"]]
names = {}
for r in rows:
    d = tuple(x for x in r["test"] if x.startswith("TEST")); names.setdefault(d, None)
for d in names: names[d] = run.build(defines=list(d))
def one(r):
    d = tuple(x for x in r["test"] if x.startswith("TEST")); e = dict(x.split("=") for x in r["test"] if not x.startswith("TEST"))
    b = boards.board(r["task"]); random.Random(1000 * r["task"] + r["seed"]).shuffle(b["fixedStarts"])
    t = subprocess.run([run.OUT / names[d], "64"], input=boards.text(r["task"], b, turns), text=True, capture_output=True, env={**os.environ, **e}).stderr
    (run.OUT / f"trace-{r['task']}-{r['seed']}.txt").write_text(t)
    c = collections.Counter(); at = collections.defaultdict(set); n = 0
    for l in t.splitlines():
        m = re.match(r"T(\d+) vote \d+ of \d+, not:(.*)", l)
        if m and int(m[1]) >= 5000:
            n += 1
            for w in re.findall(r"(\d+:\d\.\d)(\(\S+\))", m[2]): c[w[0]] += 1; at[w[0]].add(w[1])
    return f"{r['test']} {r['task']}:{r['seed']} home {r.get('crates_home')} windows {n}: " + ", ".join(f"{k} x{v} at {' '.join(sorted(at[k])[:4])}" for k, v in c.most_common(4))
print(*run.many([(r,) for r in rows], one), sep="\n")
