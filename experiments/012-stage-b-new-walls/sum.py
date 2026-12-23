#!/usr/bin/env python3
"""sum.py FILE...: per kind of board: solved, without a reset, used the depot. -v: also every game that failed or needed a reset, attempt by attempt"""
import collections, json, sys
for f in [a for a in sys.argv[1:] if a != "-v"]:
    rows = [json.loads(l) for l in open(f)]; d = collections.defaultdict(list)
    for r in rows: d[r["task"] // 1000 * 1000 if r["task"] >= 1000 else r["task"]].append(r)
    print(f)
    for k, q in sorted(d.items()):
        t = sorted(r["turns"] for r in q if r["solved"])
        print(f"  {k}: solved {len(t)}/{len(q)}, first try {sum(r['solved'] > 0 and not r['resets'] for r in q)}, depot {sum(r['switched'] > 0 for r in q)}, packs {sorted(r['packs'] for r in q)}, turns {t and (t[0], t[len(t) // 2], t[-1])}, bytes {max(r['peak_bytes'] for r in q)}, wrong {sum(r['wrong'] for r in q)}, desync {sum(r['desync'] for r in q)}, invalid {sum(r['invalid'] for r in q)}, slowest {max(r['slowest_ms'] for r in q):.0f} ms")
    print(f"  all: {sum(r['solved'] > 0 for r in rows)}/{len(rows)}, depot {sum(r['switched'] > 0 for r in rows)}, solved with depot {sum(r['solved'] > 0 and r['switched'] > 0 for r in rows)}")
    if "-v" in sys.argv:
        for r in rows:
            if not r["solved"] or r["resets"]:
                print(f"  {r['task']}:{r['seed']} solved {r['solved']} home {r.get('crates_home')}/{r.get('crates')}")
                for a in r["attempts"]: print("     ", json.dumps(a).replace('"', ''))
