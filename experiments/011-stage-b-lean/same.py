#!/usr/bin/env python3
"""same.py A.jsonl B.jsonl: do two sets of games have the same actions in every turn?"""
import json, sys
a, b = [{(r["task"], r["seed"]): r for r in map(json.loads, open(f))} for f in sys.argv[1:3]]
for k in a: 
    if k in b and a[k]["actions"] != b[k]["actions"]: print(k, a[k]["solved"], b[k]["solved"], "aborts", b[k]["aborts"], "resets", b[k]["resets"])
print("same actions", sum(k in b and a[k]["actions"] == b[k]["actions"] for k in a), "of", len(a))
