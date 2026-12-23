#!/usr/bin/env python3
"""solvable.py BOARDS [NAME...]: is there an order that moves every crate once, straight to its own goal, with four ants that can also WALK to each
crate past the others? Independent of the solver. newwalls.py only makes sure that every crate can be pushed. 'no' may miss walks round far loops."""
import concurrent.futures, json, sys
AROUND = ((0, 1), (1, 0), (0, -1), (-1, 0))
def flood(seeds, solid, near=None):
    todo = [q for q in seeds if q not in solid][:1]; seen = set(todo)
    while todo:
        x, y = todo.pop()
        for a, b in AROUND:
            q = (x + a, y + b)
            if q not in seen and q not in solid and (near is None or (abs(q[0] - near[0]) < 16 and abs(q[1] - near[1]) < 16)): seen.add(q); todo.append(q)
    return seen
def bring(body, start, goal, solid, crew):         # where the crew stands afterwards, or None
    at = lambda p: {(p[0] + x, p[1] + y) for x, y in body}
    zone = flood([crew], solid | at(start)); todo = [(start, None)]; seen = set()
    for p, came in todo:
        crate = at(p); z = None
        for d in AROUND:
            q = (p[0] + d[0], p[1] + d[1])
            if (q, d) in seen or at(q) & solid: continue
            behind = {(x - d[0], y - d[1]) for x, y in crate} - crate - solid
            behind = {(x, y) for x, y in behind if (x - d[0], y - d[1]) not in crate}  # the crate would run over an ant in a gap one tile deep
            if len(behind) < 4: continue
            if came is None: behind &= zone
            elif came != d:
                z = z or flood([(x - came[0], y - came[1]) for x, y in sorted(crate) if (x - came[0], y - came[1]) not in crate], solid | crate, p); behind &= z
            if len(behind) < 4: continue
            if q == goal: return min(behind)
            seen.add((q, d)); todo.append((q, d))
    return None
def check(b):
    wall = {(x, y) for y, r in enumerate(b["map"]) for x, c in enumerate(r) if c == "#"}
    L = [([(x, y) for y, r in enumerate(l["shape"]) for x, c in enumerate(r) if c == "#"], tuple(l["start"]), tuple(l["target"])) for l in b["mazeLoads"]]
    tiles = lambda k, p: {(p[0] + x, p[1] + y) for x, y in L[k][0]}; dead = set()
    def go(left, crew):
        if not left: return []
        if left in dead: return None
        for k in sorted(left):
            solid = wall.union(*(tiles(j, L[j][1]) if j in left else tiles(j, L[j][2]) for j in range(len(L)) if j != k))
            end = bring(L[k][0], L[k][1], L[k][2], solid, crew)
            if end and (rest := go(left - {k}, end)) is not None: return [k] + rest
        dead.add(left); return None
    return b["name"], go(frozenset(range(len(L))), tuple(b["fixedStarts"][0]))
if __name__ == "__main__":
    B = [json.loads(l) for l in open(sys.argv[1])]; want = {int(a) for a in sys.argv[2:]}
    with concurrent.futures.ProcessPoolExecutor(4) as p:
        for name, order in p.map(check, [b for b in B if not want or b["name"] in want]): print(name, order or "NO", flush=True)
