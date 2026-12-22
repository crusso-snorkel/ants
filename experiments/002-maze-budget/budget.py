#!/usr/bin/env python3
"""Turn-budget estimates for the development mazes. A planning aid outside the solver.

It reads full maps, which ants never see. Exploration is simulated with only a 5x5 view and the
engine's walking rules. Push routes are shortest paths on the full map.
Models: 'solo' ants never share; 'meet' ants merge maps when they see each other. Both assume
correct positions and unlimited memory, and explore everything before walking to a crate.
Prints one JSON line per maze. A null means not reached within 6,000 simulated turns.
"""
import heapq, itertools, json, multiprocessing, pathlib, random
from collections import deque
ROOT = pathlib.Path(__file__).resolve().parents[2]
KIT = ROOT / "kit_ants_v0.15.0"
DIRS = ((0, -1), (1, 0), (0, 1), (-1, 0))

def explore(d, share, limit=6000):
    w, h = d["width"], d["height"]
    solid = bytearray(c == "#" for r in d["map"] for c in r)
    crate = [y * w + x for b in d["blocks"] for x, y in b["tiles"]]
    for c in crate: solid[c] = 1
    n = d["playerCount"]
    pos = [y * w + x for x, y in d["fixedStarts"]]
    known = [bytearray(w * h) for _ in range(n)]     # 0 unknown, 1 open, 2 solid
    path, finished, arrived = [[] for _ in range(n)], [None] * n, [None] * n
    rng = random.Random(1)
    # Muster anywhere within three tiles of a crate.
    near = bytearray(w * h)
    for c in crate:
        for dy in range(-3, 4):
            for dx in range(-3, 4):
                x, y = c % w + dx, c // w + dy
                if 0 <= x < w and 0 <= y < h: near[y * w + x] = 1
    window = []
    for p in range(w * h):
        window.append([y * w + x for y in range(max(0, p // w - 2), min(h, p // w + 3))
                       for x in range(max(0, p % w - 2), min(w, p % w + 3))])
    def route(i, want, avoid=()):
        k, back, q = known[i], dict.fromkeys(avoid), deque([pos[i]])
        back[pos[i]] = None
        while q:
            p = q.popleft()
            if want(k, p):
                out = []
                while back[p] is not None: out.append(p); p = back[p]
                return out          # reversed: next step is last
            for s in (-w, 1, w, -1):
                if k[p + s] == 1 and p + s not in back: back[p + s] = p; q.append(p + s)
        return None
    frontier = lambda k, p: not (k[p - 1] and k[p + 1] and k[p - w] and k[p + w])
    for t in range(limit):
        for i in range(n):
            for c in window[pos[i]]: known[i][c] = 2 if solid[c] else 1
        if share:
            for i in range(n):
                for j in range(i):
                    if abs(pos[i] % w - pos[j] % w) < 3 and abs(pos[i] // w - pos[j] // w) < 3:
                        merged = bytearray(map(max, known[i], known[j]))
                        known[i][:] = merged; known[j][:] = merged
        want = [None] * n
        for i in range(n):
            if arrived[i] is not None: continue
            goal = path[i][0] if path[i] else None
            stale = goal is None or (finished[i] is None and not frontier(known[i], goal))
            if stale:
                r = route(i, frontier) if finished[i] is None else None
                if r is None:
                    if finished[i] is None: finished[i] = t
                    r = route(i, lambda k, p: near[p])
                    if not r: arrived[i] = t; continue
                path[i] = r
            if path[i]: want[i] = path[i][-1]
        if all(a is not None for a in arrived): break
        held = set(pos)
        for i in range(n):
            if want[i] is None: continue
            if want[i] in held:     # blocked: sidestep at random and plan again
                # Go around the ants in sight, or to another goal. Failing that, step aside.
                seen = [p for p in pos if p != pos[i] and p in window[pos[i]]]
                again = route(i, frontier if finished[i] is None else lambda k, p: near[p], seen)
                free = [pos[i] + s for s in (-w, 1, w, -1) if known[i][pos[i] + s] == 1 and pos[i] + s not in held]
                if again and rng.random() < .8: path[i] = again
                elif free: pos[i] = rng.choice(free); held.add(pos[i]); path[i] = []
                continue
            held.add(want[i]); pos[i] = want[i]; path[i].pop()
    last = lambda v: None if None in v else max(v)      # None: not reached within the limit
    return {"first_map": min((f for f in finished if f is not None), default=None),
            "map_complete": last(finished), "all_at_crate": last(arrived)}

def push_plan(d, shape, start, goals):
    """Dijkstra over (crate corner, pushing direction). Returns {goal: (turns, pushes, face changes)}."""
    w, h = d["width"], d["height"]
    solid = bytearray(c == "#" for r in d["map"] for c in r)
    cells = set(shape)
    contact = [sorted((x - dx, y - dy) for x, y in shape if (x - dx, y - dy) not in cells) for dx, dy in DIRS]
    fits = {}
    def fit(x, y):
        if (x, y) not in fits:
            fits[x, y] = all(0 <= x + u < w and 0 <= y + v < h and not solid[(y + v) * w + x + u] for u, v in shape)
        return fits[x, y]
    def stand(x, y, k):
        free = [(x + u, y + v) for u, v in contact[k] if 0 <= x + u < w and 0 <= y + v < h and not solid[(y + v) * w + x + u]]
        m = max(0, (len(free) - 4) // 2)
        return free[m:m + 4] if len(free) >= 4 else None
    memo = {}
    def turns_from(x, y, k):
        if (x, y, k) in memo: return memo[x, y, k]
        faces = {j: s for j in range(4) if j != k and (s := stand(x, y, j)) and fit(x + DIRS[j][0], y + DIRS[j][1])}
        out, here = {}, stand(x, y, k)
        if here and faces:
            need = set().union(*map(set, faces.values()))
            q, dist = deque([here[1]]), {here[1]: 0}
            while q and need:
                p = q.popleft(); need.discard(p)
                if dist[p] > 80: break
                for dx, dy in DIRS:
                    a, b = p[0] + dx, p[1] + dy
                    if (a, b) not in dist and not solid[b * w + a] and (a - x, b - y) not in cells:
                        dist[a, b] = dist[p] + 1; q.append((a, b))
            for j, s in faces.items():
                if all(p in dist for p in s): out[j] = max(dist[p] for p in s) + 4   # + queueing allowance
        memo[x, y, k] = out
        return out
    heap = [(0, 0, 0, *start, k) for k in range(4) if stand(*start, k)]
    seen, found, goals = set(), {}, set(goals)
    while heap and goals - set(found):
        t, pushes, changes, x, y, k = heapq.heappop(heap)
        if (x, y, k) in seen: continue
        seen.add((x, y, k))
        if (x, y) in goals: found.setdefault((x, y), (t, pushes, changes))
        dx, dy = DIRS[k]
        if stand(x, y, k) and fit(x + dx, y + dy): heapq.heappush(heap, (t + 1, pushes + 1, changes, x + dx, y + dy, k))
        for j, c in turns_from(x, y, k).items(): heapq.heappush(heap, (t + c, pushes, changes + 1, x, y, j))
    return found

def loads(task_number):
    name = (KIT / "services/engine/tasks/practice/order.txt").read_text().split()[task_number - 1]
    t = json.loads((KIT / f"services/engine/tasks/practice/{name}.json").read_text())
    square = [(x, y) for y in range(4) for x in range(4)]
    s = t.get("mapScale", 4)
    out = [("square", square, (x * s, y * s)) for y, r in enumerate(t["map"]) for x, c in enumerate(r) if c in "$*"]
    pads = [("square", (x * s, y * s)) for y, r in enumerate(t["map"]) for x, c in enumerate(r) if c in ".*"]
    for l in t.get("mazeLoads", []):
        tiles = [(x, y) for y, r in enumerate(l["shape"]) for x, c in enumerate(r) if c == "#"]
        out.append(("/".join(l["shape"]), tiles, tuple(l["start"]))); pads.append(("/".join(l["shape"]), tuple(l["target"])))
    return out, pads, t.get("pushersRequired")

def one(task_and_part):
    task, part = task_and_part
    d = json.loads((KIT / f"environment/tasks/train/{task:03}.json").read_text())
    if part != "push": return task, {part: explore(d, part == "meet")}
    crates, pads, pushers = loads(task)
    table = [push_plan(d, tiles, start, [p for s, p in pads if s == sig]) for sig, tiles, start in crates]
    best = None
    for order in itertools.permutations(range(len(pads))):
        if all(crates[i][0] == pads[j][0] and pads[j][1] in table[i] for i, j in enumerate(order)):
            total = sum(table[i][pads[j][1]][0] for i, j in enumerate(order))
            if best is None or total < best[0]: best = (total, order)
    out = {"size": [d["width"], d["height"]], "ants": d["playerCount"], "crates": len(crates),
           "crate_tiles": [len(c[1]) for c in crates], "pushersRequired": pushers}
    if best:
        out["per_crate_turns_pushes_changes"] = [table[i][pads[j][1]] for i, j in enumerate(best[1])]
        out["push_turns_sum"] = best[0]
    else: out["push_turns_sum"] = None; out["unroutable_alone"] = [i for i, t in enumerate(table) if not t]
    return task, {"push": out}

if __name__ == "__main__":
    tasks = json.loads((ROOT / "experiments/splits.json").read_text())["families"]["maze"]["development"]
    results = {t: {} for t in tasks}
    jobs = [(t, p) for t in reversed(tasks) for p in ("solo", "meet", "push")]
    with multiprocessing.Pool(10) as pool:
        for task, part in pool.imap_unordered(one, jobs): results[task].update(part)
    for t in tasks:
        r = results[t]; print(json.dumps({"task": t, **r["push"], "solo": r["solo"], "meet": r["meet"]}))
