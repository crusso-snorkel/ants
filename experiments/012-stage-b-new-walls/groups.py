#!/usr/bin/env python3
"""groups.py BOARDS NAME...: as solvable.py, but four pushers only stand on four neighbouring places of a side, as stage A's planner has it.
all: every such group. four, two, one: only the first groups, as when the planner's table has no room for more."""
import json, sys, concurrent.futures, solvable as o
def groups(body, d, mode):
    S = set(body); P = [(u, v) for a in range(-1, 25) for b in range(-1, 25) for u, v in [(b, a) if d[0] else (a, b)] if (u, v) not in S and (u + d[0], v + d[1]) in S and (u - d[0], v - d[1]) not in S]
    n = len(P); g = min(4, n - 3)
    f = [] if n < 4 else range(n - 3) if mode == "all" else [((n - 4) // 2 + i) % g if g == n - 3 else ((n - 4) * (2 * ((i + 1) % 4) + 1)) // 8 for i in range(g)][:{"four": 4, "two": 2, "one": 1}[mode]]
    return [P[i:i + 4] for i in f]
def bring(body, start, goal, solid, crew):
    G = {d: groups(body, d, MODE) for d in o.AROUND}; at = lambda p: {(p[0] + x, p[1] + y) for x, y in body}
    zone = o.flood([crew], solid | at(start)); todo = [(start, None, None)]; seen = set()
    for p, came, cg in todo:
        crate = at(p); z = None
        for d in o.AROUND:
            q = (p[0] + d[0], p[1] + d[1])
            if at(q) & solid: continue
            for i, g in enumerate(G[d]):
                t = [(p[0] + x, p[1] + y) for x, y in g]
                if (q, d, i) in seen or any(k in solid for k in t): continue
                if came is None: ok = zone
                elif (came, cg) == (d, i): ok = t
                else: ok = z = z or o.flood([(p[0] + x, p[1] + y) for x, y in G[came][cg]], solid | crate, p)
                if any(k not in ok for k in t): continue
                if q == goal: return t[1]
                seen.add((q, d, i)); todo.append((q, d, i))
    return None
def f(j):
    global MODE; b, MODE = j; o.bring = bring; return b["name"], MODE, o.check(b)[1] or "NO"
if __name__ == "__main__":
    B = [b for b in map(json.loads, open(sys.argv[1])) if str(b["name"]) in sys.argv[2:]]
    with concurrent.futures.ProcessPoolExecutor(4) as p:
        for r in p.map(f, [(b, m) for b in B for m in ("all", "four", "one")]): print(*r, flush=True)
