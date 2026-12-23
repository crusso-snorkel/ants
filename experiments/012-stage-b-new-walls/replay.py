#!/usr/bin/env python3
"""replay.py TASK:SEED...  [-DNAME=V]: single games, with what happened in every attempt"""
import json, sys
import run
d = [a[2:] for a in sys.argv[1:] if a.startswith("-D")]; name = run.build(defines=d)
games = [tuple(map(int, a.split(":"))) for a in sys.argv[1:] if ":" in a]
for r in run.many(games, lambda t, s: run.play(name, t, s)):
    print(f"maze {r['task']}:{r['seed']} solved {r['solved']} turns {r.get('turns')} resets {r.get('resets')} home {r.get('crates_home')}/{r.get('crates')} {r.get('crashed', '')}")
    for a in r.get("attempts", []): print("   ", json.dumps(a).replace('"', ''))
