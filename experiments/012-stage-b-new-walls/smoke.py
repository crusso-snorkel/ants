#!/usr/bin/env python3
"""smoke.py [-DNAME=V...]: the short check after every edit: the layouts that failed before, and some development mazes of every size"""
import sys, time, run
GAMES = [(20, 7002), (18, 5010), (9, 13), (17, 5001), (4, 0), (9, 1), (12, 0), (13, 0), (16, 0), (19, 0), (20, 0)]
began = time.time(); name = run.build(defines=[a[2:] for a in sys.argv[1:]], name="smoke"); rows = run.many(GAMES, lambda t, s: run.play(name, t, s))
for r in rows: print(f"maze {r['task']}:{r['seed']} solved {r['solved']} resets {r.get('resets')} aborts {r.get('aborts')} wrong {r.get('wrong')} desync {r.get('desync')} stopped {r.get('stopped')}")
print(f"{sum(r['solved'] > 0 for r in rows)}/{len(rows)} in {time.time() - began:.0f} s")
