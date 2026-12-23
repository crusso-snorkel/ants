#!/usr/bin/env python3
"""newwalls.py FIRST COUNT OUT [KIND...]: made-up mazes that need the depot, COUNT of each kind. Long winding corridors (a tree with few loops), narrow and wide,
with bumps on the walls, and as much area per ant as the development mazes have. Solvable by construction: crate after crate, the goal is a place
to which four ants can push it, walking around it where they have to, while all others stand still. As on every development maze, crates and goals
keep one tile away from the walls. Every board has its own seed."""
import concurrent.futures, json, pathlib, random, sys
HERE = pathlib.Path(__file__).resolve().parent; sys.path.insert(0, str(HERE.parents[1] / "tests"))
import check_solver
#        first number, cells, pitch, crates, share of wall tiles with a bump, loops
KINDS = {"narrow3": (10000, 12, 7, 3, .10, 3), "narrow5": (11000, 15, 7, 5, .10, 4), "mid4": (12000, 11, 9, 4, .16, 2), "mid6": (13000, 12, 9, 6, .16, 4), "wide5": (14000, 9, 11, 5, .22, 2),
         "many7": (15000, 13, 8, 7, .10, 4), "many8": (16000, 12, 9, 8, .12, 5)}   # these with longer ways to push, so that they need more packs
AROUND = ((0, 1), (1, 0), (0, -1), (-1, 0))
def corridors(rng, cells, P, loops, rough):
    size = P * cells + 1; wall = {(x, y) for x in range(size) for y in range(size) if x % P == 0 or y % P == 0}
    def knock(a, b):
        (x, y), (u, v) = min(a, b), max(a, b)
        wall.difference_update((P * u, P * y + k) if x != u else (P * x + k, P * v) for k in range(1, P))
    todo = [(rng.randrange(cells), rng.randrange(cells))]; seen = set(todo)
    while todo:
        x, y = todo[-1]; options = [(x + a, y + b) for a, b in AROUND if 0 <= x + a < cells and 0 <= y + b < cells and (x + a, y + b) not in seen]
        if not options: todo.pop(); continue
        c = rng.choice(options); knock((x, y), c); seen.add(c); todo.append(c)
    for _ in range(loops):
        x, y = rng.randrange(cells - 1), rng.randrange(cells - 1); knock((x, y), rng.choice(((x + 1, y), (x, y + 1))))
    for x, y in sorted(wall):
        for a, b in AROUND:
            if rng.random() < rough / 2 and 0 < x + a < size - 1 and 0 < y + b < size - 1: wall.add((x + a, y + b))
    return size, wall
def reach(start, body, solid, most=700):
    """corner -> number of pushes, for every place that four ants can push the crate to from here"""
    at = lambda p: {(p[0] + x, p[1] + y) for x, y in body}
    def region(p, crate, seeds):                   # where the ants can walk to, near the crate
        todo = [q for q in seeds if q not in solid and q not in crate]; todo = todo[:1]; seen = set(todo)
        while todo:
            x, y = todo.pop()
            for a, b in AROUND:
                q = (x + a, y + b)
                if q not in seen and q not in solid and q not in crate and abs(q[0] - p[0]) < 13 and abs(q[1] - p[1]) < 13: seen.add(q); todo.append(q)
        return seen
    found, seen, todo = {start: 0}, set(), [(start, None)]
    for p, came in todo:
        if len(found) > most: break
        crate = at(p); zone = None
        for d in AROUND:
            q = (p[0] + d[0], p[1] + d[1])
            if (q, d) in seen or at(q) & solid: continue
            behind = {(x - d[0], y - d[1]) for x, y in crate} - crate - solid
            if len(behind) < 4: continue
            if came and came != d:                 # they stand where the last push left them, and have to walk around
                zone = zone or region(p, crate, [(x - came[0], y - came[1]) for x, y in sorted(crate)])
                behind &= zone
                if len(behind) < 4: continue
            seen.add((q, d)); found.setdefault(q, found[p] + 1); todo.append((q, d))
    return found
def make(kind, i):
    first, cells, P, loads, rough, loops = KINDS[kind]; rng = random.Random(first + i)
    ring = lambda ts: {(x + u, y + v) for x, y in ts for u in (-1, 0, 1) for v in (-1, 0, 1)}
    while True:
        size, wall = corridors(rng, cells, P, loops, rough); shapes, starts, ends = [], [], []
        body = lambda k, at: {(at[0] + x, at[1] + y) for y, r in enumerate(shapes[k]) for x, c in enumerate(r) if c == "#"}
        for k in range(loads):
            for _ in range(3000):
                if len(shapes) == k: shapes.append(None)
                shapes[k] = check_solver.odd_shape(rng, min(P - 3, 7)); at = (rng.randrange(1, size - 8), rng.randrange(1, size - 8)); t = body(k, at)
                if max(max(p) for p in t) < size - 1 and not ring(t) & wall and not ring(t) & set().union(*(body(j, starts[j]) for j in range(k))): starts.append(at); break
            else: break
        if len(starts) < loads: continue
        for k in range(loads):
            others = set().union(*(ring(body(j, starts[j])) for j in range(k + 1, loads)), *(ring(body(j, ends[j])) for j in range(k)))
            f = reach(starts[k], [(x, y) for y, r in enumerate(shapes[k]) for x, c in enumerate(r) if c == "#"], wall | others)
            good = sorted(p for p, n in f.items() if n >= (30 if kind[:4] == 'many' else 12) and not ring(body(k, p)) & wall and not body(k, p) & set().union(*(body(j, starts[j]) for j in range(loads))))
            if not good: break
            ends.append(rng.choice(good))
        if len(ends) == loads: break
    taken = wall | set().union(*(body(k, starts[k]) for k in range(loads)))
    free = [(x, y) for x in range(size) for y in range(size) if (x, y) not in taken]; one = [rng.choice(free)]; seen = set(one); all_ = set(free)
    while one:
        x, y = one.pop()
        for a, b in AROUND:
            q = (x + a, y + b)
            if q in all_ and q not in seen: seen.add(q); one.append(q)
    if len(seen) < .9 * len(free): return make(kind, i + 1000)
    ants = 4 + 2 * loads
    return {"id": "made-up", "family": "maze", "map": ["".join("#" if (x, y) in wall else " " for x in range(size)) for y in range(size)], "mapScale": 1, "antCount": ants,
            "fixedStarts": [list(p) for p in rng.sample(sorted(seen), ants)], "mazeLoads": [{"shape": s, "start": list(a), "target": list(b)} for s, a, b in zip(shapes, starts, ends)], "name": first + i % 1000, "kind": kind}
if __name__ == "__main__":
    first, count = int(sys.argv[1]), int(sys.argv[2]); kinds = sys.argv[4:] or list(KINDS)[:5]
    with concurrent.futures.ProcessPoolExecutor(8) as pool: done = list(pool.map(make, [k for k in kinds for _ in range(count)], [i for _ in kinds for i in range(first, first + count)]))
    (HERE / sys.argv[3]).write_text("".join(json.dumps(b) + "\n" for b in done))
    print(len(done), {k: next(len(b["map"]) for b in done if b["kind"] == k) for k in kinds})
