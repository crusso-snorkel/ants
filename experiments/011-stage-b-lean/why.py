#!/usr/bin/env python3
"""why.py FILE...: the games of a result file that had trouble"""
import json, sys
for f in sys.argv[1:]:
    for r in map(json.loads, open(f)):
        if r.get("resets") or r.get("aborts") or not r["solved"] or r.get("lost") or r.get("wrong"): print(r["task"], r["seed"], "solved", r["solved"], {k: r[k] for k in ("ready", "handed_out", "pushing", "resets", "first_reset", "trouble", "votes", "best_vote", "aborts", "failed", "crates_home", "lost", "wrong", "crashed") if r.get(k)})
