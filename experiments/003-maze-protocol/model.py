#!/usr/bin/env python3
"""Protocol model for the development mazes: explore, sync, gather at assigned spots, reserve, push.

A planning aid outside the solver; it reads full boards. Differences from 002-maze-budget/budget.py:
- ants merge only after both stood still for a turn, or freely once in the same frame
- every ant with a complete map computes the same list of gathering spots and takes the one for its ID;
  spots lie outside crate rings, never cut the floor, and chain in sight of each other
- head-on ants use the design's tunnel rule (retreat, inherited yielding, held priority, escalation)
- crates are routed one after another with all other crates as obstacles, two turns per push;
  the order is searched with backtracking for at most 40 seconds a maze
- parking must lie outside everything the crew needs for every crate
Still assumed: unlimited memory, a central view of who yields to whom, and all face changes at an estimate.
Usage: model.py [TASK...]     One JSON line per maze. null means it did not happen.
"""
import heapq, json, multiprocessing, pathlib, sys, time
from collections import deque
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "experiments/002-maze-budget"))
from budget import DIRS, KIT, loads

def bfs(start, open_, w, goal=None):
    back, q = {start: None}, deque([start])
    while q:
        p = q.popleft()
        if goal and goal(p):
            out = []
            while back[p] is not None: out.append(p); p = back[p]
            return out                      # next step is last
        for s in (-w, 1, w, -1):
            if p + s not in back and open_(p + s): back[p + s] = p; q.append(p + s)
    return None if goal else back

def keeps_floor(p, free, w):
    """True if taking p leaves its free neighbours joined to each other within the 3x3 around it."""
    ring = [p + s for s in (-w - 1, -w, -w + 1, 1, w + 1, w, w - 1, -1)]
    on = [r in free for r in ring]
    sides = [i for i in (1, 3, 5, 7) if on[i]]
    if not sides: return False
    seen, stack = {sides[0]}, [sides[0]]
    while stack:
        i = stack.pop()
        for j in ((i + 1) % 8, (i - 1) % 8):
            if on[j] and j not in seen: seen.add(j); stack.append(j)
    return all(i in seen for i in sides)

def pick(n, floor, avoid, origin, w, chain):
    """n standing spots nearest to origin that never cut the free floor. chain: each in sight of another."""
    free, spots = set(floor), []
    order = list(bfs(origin, floor.__contains__, w))
    while len(spots) < n:
        for p in order:
            if p in avoid or p not in free or not keeps_floor(p, free, w): continue
            if chain and spots and not any(abs(p % w - s % w) < 3 and abs(p // w - s // w) < 3 for s in spots): continue
            free.discard(p)
            if all(any(q + s in free for s in (-w, 1, w, -1)) for q in spots + [p]): spots.append(p); break
            free.add(p)         # it would wall in an earlier spot
        else: return None if chain else spots
    return spots

def around(cells, w, r):
    return {c + dy * w + dx for c in cells for dy in range(-r, r + 1) for dx in range(-r, r + 1)}

def gather(d, limit=6000):
    w, h, n = d["width"], d["height"], d["playerCount"]
    solid = bytearray(c == "#" for r in d["map"] for c in r)
    crates = [{y * w + x for x, y in b["tiles"]} for b in d["blocks"]]
    for c in set().union(*crates): solid[c] = 1
    pos = [y * w + x for x, y in d["fixedStarts"]]
    floor = set(bfs(pos[0], lambda p: not solid[p], w))
    # The same rule for every complete map: the topmost, then leftmost crate.
    home = min(crates, key=min)
    origin = min(c + s for c in home for s in (-w, 1, w, -1) if c + s in floor)      # a floor tile touching it
    spots = pick(n, floor, around(set().union(*crates), w, 2), origin, w, True)
    if spots is None: return {"spots": None}, None, floor, crates
    spot_set = set(spots)
    known, frame = [bytearray(w * h) for _ in range(n)], list(range(n))
    path, done_map, at = [[] for _ in range(n)], [None] * n, [None] * n
    still, sync, yields, idle = [False] * n, [0] * n, [None] * n, [0] * n
    window = {p: [y * w + x for y in range(max(0, p // w - 2), min(h, p // w + 3)) for x in range(max(0, p % w - 2), min(w, p % w + 3))]
              for p in floor}
    frontier = lambda k, p: not (k[p - 1] and k[p + 1] and k[p - w] and k[p + w])
    stats = {"yields": 0, "inherited": 0, "escalations": 0}
    rank = lambda i: (0 if yields[i] is None and idle[i] and held[i] else 1, i)
    held = [False] * n
    def retreat(i, foe, extra=()):
        """Nearest tile off the other ant's route that i can reach without crossing it."""
        ban = set(path[foe]) | {pos[foe]} | set(extra)
        k = known[i]
        taken = {pos[j] for j in range(n) if at[j] is not None} | {y[0] for j, y in enumerate(yields) if y and j != i}
        r = bfs(pos[i], lambda p: k[p] == 1 and p not in taken and p != pos[foe], w, lambda p: p not in ban and p != pos[i])
        return r
    for t in range(limit):
        near = [[j for j in range(n) if j != i and abs(pos[i] % w - pos[j] % w) < 3 and abs(pos[i] // w - pos[j] // w) < 3] for i in range(n)]
        old, hold, was = {}, [False] * n, frame[:]
        copy = lambda j: old.setdefault(j, bytes(known[j]))
        for i in range(n):
            for j in near[i]: copy(j)
        for i in range(n):
            odd = [j for j in near[i] if was[j] != was[i]]
            sync[i] = sync[i] + 1 if odd else 0
            hold[i] = sync[i] in (1, 2)
            if sync[i] > 6: sync[i] = 0
            for j in near[i]:
                if (was[j] == was[i] or (still[i] and still[j])) and old[j] != known[i]:
                    known[i][:] = bytes(map(max, known[i], old[j]))
                if still[i] and still[j]: frame[i] = min(frame[i], was[j])
            for c in window[pos[i]]: known[i][c] = 2 if solid[c] else 1
        want = [None] * n
        for i in range(n):
            if hold[i]: continue
            if yields[i]:
                q, foe, until = yields[i]
                near_foe = foe in near[i]
                if t > until or (pos[i] == q and not near_foe): yields[i] = None; path[i] = []; held[foe] = False
                elif pos[i] == q: continue
            if not yields[i]:
                if done_map[i] is None and (not path[i] or not frontier(known[i], path[i][0])):
                    k = known[i]
                    r = bfs(pos[i], lambda p: k[p] == 1, w, lambda p: frontier(k, p))
                    if r is None: done_map[i] = t; path[i] = []
                    else: path[i] = r
                if done_map[i] is not None:
                    if pos[i] == spots[i]:
                        if at[i] is None: at[i] = t
                        continue
                    if not path[i]: path[i] = bfs(pos[i], lambda p: known[i][p] == 1 and (p == spots[i] or p not in spot_set), w, lambda p: p == spots[i])
            if path[i]: want[i] = path[i][-1]
        if all(a is not None for a in at): break
        busy = {p: j for j, p in enumerate(pos)}
        # Head-on meetings.
        for i in range(n):
            if want[i] is None or want[i] not in busy: continue
            j = busy[want[i]]
            seen = {pos[k] for k in near[i]}
            if at[j] is not None or want[j] is None or want[j] == pos[i] or idle[i] > 3:
                k = known[i]
                if not yields[i]:
                    goal = path[i][0]
                    shut = seen | spot_set - {goal} if done_map[i] is not None else seen
                    r = bfs(pos[i], lambda p: k[p] == 1 and p not in shut, w, lambda p: p == goal)
                    if r and (at[j] is not None or len(r) <= len(path[i]) + 12): path[i] = r; want[i] = r[-1]; continue
                if at[j] is not None or hold[j] or hold[i]: continue
                if yields[i] and yields[i][1] != j:       # an ant that is backing off needs this tile: pass it on
                    if not yields[j]:
                        r = retreat(j, yields[i][1], [pos[i], *path[i]])
                        if r: yields[j] = (r[0], yields[i][1], t + 40); path[j] = r; stats["inherited"] += 1; want[j] = r[-1]
                    continue
                if yields[j] or yields[i] or want[j] != pos[i]: continue
                loser, winner = (i, j) if rank(i) > rank(j) else (j, i)
                r = retreat(loser, winner)
                if r is None: loser, winner = winner, loser; r = retreat(loser, winner)     # dead end: the other one backs out
                if r is None: continue
                yields[loser] = (r[0], winner, t + 40); path[loser] = r; want[loser] = r[-1]; held[winner] = True; want[winner] = None
                stats["yields"] += 1
        # Walk with the engine's rules: no occupied tiles, lowest ID first.
        taken = set(pos)
        for i in range(n):
            still[i] = True
            if want[i] is not None and want[i] not in taken:
                taken.add(want[i]); pos[i] = want[i]; path[i].pop(); still[i] = False; idle[i] = 0
            elif at[i] is None and not (yields[i] and pos[i] == yields[i][0]): idle[i] += 1
            if idle[i] > 50:                # repeated deadlock: a longer retreat, different for each ant
                k, far = known[i], 8 + (7 * i + t) % 17
                reach = bfs(pos[i], lambda p: k[p] == 1 and p not in {pos[j] for j in near[i]}, w)
                options = [p for p in reach if abs(p % w - pos[i] % w) + abs(p // w - pos[i] // w) >= far] or list(reach)
                q = options[0]
                path[i] = bfs(pos[i], lambda p: p in reach, w, lambda p: p == q) or []
                yields[i] = (q, i, t + 60); idle[i] = 0; stats["escalations"] += 1
    last = lambda v: None if None in v else max(v)
    return {"map_complete": last(done_map), "all_gathered": last(at), "arrived": sum(a is not None for a in at), **stats}, spots, floor, crates

def route(w, solid, shape, start, goals):
    """Dijkstra over (corner, side). Returns (turns, pushes, changes, goal, reserved tiles, end stand)."""
    cells = set(shape)
    contact = [sorted((y - dy) * w + x - dx for x, y in shape if (x - dx, y - dy) not in cells) for dx, dy in DIRS]
    own = [y * w + x for x, y in shape]; own_set = set(own)
    step = [dy * w + dx for dx, dy in DIRS]
    fits, memo = {}, {}
    def fit(c):
        if c not in fits: fits[c] = not any(solid[c + o] for o in own)
        return fits[c]
    def stand(c, k):
        free = [c + o for o in contact[k] if not solid[c + o]]
        m = max(0, (len(free) - 4) // 2)
        return free[m:m + 4] if len(free) >= 4 else None
    def turns_from(c, k):
        if (c, k) in memo: return memo[c, k]
        out, here = {}, stand(c, k)
        faces = {j: s for j in range(4) if j != k and fit(c + step[j]) and (s := stand(c, j))} if here else {}
        need, back, dist = set().union(*map(set, faces.values())) if faces else set(), {}, {}
        if need:
            q = deque([here[1]]); dist[here[1]] = 0; back[here[1]] = None; need |= set(here)
            while q and need:
                p = q.popleft(); need.discard(p)
                if dist[p] > 60: break
                for s in step:
                    if p + s not in dist and not solid[p + s] and p + s - c not in own_set: dist[p + s] = dist[p] + 1; back[p + s] = p; q.append(p + s)
            for j, s in faces.items():
                if all(p in dist for p in s + here):
                    used = set()
                    for p in s + here:
                        while p is not None: used.add(p); p = back[p]
                    out[j] = (max(dist[p] for p in s) + 5, used)     # + queueing and waiting for the even turn
        memo[c, k] = out
        return out
    heap = [(0, 0, 0, start, k, None) for k in range(4) if fit(start + step[k]) and stand(start, k)]
    seen = {}
    while heap:
        t, pushes, changes, c, k, prev = heapq.heappop(heap)
        if (c, k) in seen: continue
        seen[c, k] = prev
        if c in goals:
            used, s = set(), (c, k)
            while s:
                used |= {s[0] + o for o in own} | set(stand(*s) or ())
                if seen[s] and seen[s][0] == s[0]: used |= turns_from(*seen[s])[s[1]][1]
                s = seen[s]
            return t, pushes, changes, c, used, stand(c, k) or [c + contact[k][0]]
        if stand(c, k) and fit(c + step[k]): heapq.heappush(heap, (t + 2, pushes + 1, changes, c + step[k], k, (c, k)))
        for j, (cost, _) in turns_from(c, k).items(): heapq.heappush(heap, (t + cost, pushes, changes + 1, c, j, (c, k)))
    return None

def push_all(d, task, spots, floor):
    w, h = d["width"], d["height"]
    wall = bytearray(c == "#" for r in d["map"] for c in r)
    crates, pads, _ = loads(task)
    where = [y * w + x for _, _, (x, y) in crates]
    goals = {}
    for sig, (x, y) in pads: goals.setdefault(sig, set()).add(y * w + x)
    began, tried, best = time.time(), 0, []
    def search(where, at, left, goals, steps):
        """Depth-first over crate order, nearest crate first; every other crate is an obstacle."""
        nonlocal tried, best
        if len(steps) > len(best): best = steps
        if not left: return steps
        solid = bytearray(wall)
        for i, (_, tiles, _) in enumerate(crates):
            for x, y in tiles: solid[where[i] + y * w + x] = 1
        reach = {at: 0}; q = deque([at])
        while q:
            p = q.popleft()
            for s in (-w, 1, w, -1):
                if p + s not in reach and not solid[p + s]: reach[p + s] = reach[p] + 1; q.append(p + s)
        def side(i):
            return min((reach[where[i] + y * w + x + s] for x, y in crates[i][1] for s in (-w, 1, w, -1)
                        if where[i] + y * w + x + s in reach), default=10**6)
        for i in sorted(left, key=side):
            if side(i) == 10**6: continue
            sig, tiles, _ = crates[i]
            own = [where[i] + y * w + x for x, y in tiles]
            options = set(goals[sig])
            while options and time.time() - began < 40:
                for c in own: solid[c] = 0
                r = route(w, solid, tiles, where[i], options); tried += 1
                for c in own: solid[c] = 1
                if not r: break
                options.discard(r[3])
                done = search(where[:i] + [r[3]] + where[i + 1:], r[5][0], left - {i}, {**goals, sig: goals[sig] - {r[3]}},
                              steps + [(i, r, side(i) + 15)])       # walk there and spread over the first face
                if done: return done
        return None
    steps = search(where, spots[0], frozenset(range(len(crates))), goals, [])
    if not steps: return {"pushed": len(best), "crates": len(crates), "route_searches": tried}
    turns, walked = sum(r[0] for _, r, _ in steps), sum(k for _, _, k in steps)
    reserved, plan = set().union(*(r[4] for _, r, _ in steps)), [r[1:3] for _, r, _ in steps]
    for i, r, _ in steps: where[i] = r[3]
    out = {"pushed": len(plan), "crates": len(crates), "route_searches": tried, "push_and_change_turns": turns,
           "walk_turns": walked, "pushes_changes": plan}
    n = d["playerCount"] - 4
    ban = reserved | around({where[i] + y * w + x for i, c in enumerate(crates) for x, y in c[1]}, w, 1)
    park = pick(n, floor, ban, spots[0], w, False)
    out["spares"], out["parking_off_all_routes"] = n, len(park)
    if park: out["farthest_parking"] = max(len(bfs(spots[0], floor.__contains__, w, lambda p, q=q: p == q)) for q in park)
    out["spots_on_routes"] = sum(p in ban for p in spots)
    return out

def job(task):
    began = time.time()
    d = json.loads((KIT / f"environment/tasks/train/{task:03}.json").read_text())
    g, spots, floor, crates = gather(d)
    r = {"task": task, "ants": d["playerCount"], **g}
    if spots: r.update(push_all(d, task, spots, floor))
    if r.get("all_gathered") is not None and "walk_turns" in r:
        r["model_total"] = r["all_gathered"] + 20 + r.get("farthest_parking", 0) + r["push_and_change_turns"] + r["walk_turns"] + 15
    r["model_seconds"] = round(time.time() - began, 1)
    return r

if __name__ == "__main__":
    splits = json.loads((ROOT / "experiments/splits.json").read_text())["families"]["maze"]["development"]
    tasks = list(map(int, sys.argv[1:])) or splits
    assert set(tasks) <= set(splits), "development mazes only"
    with multiprocessing.Pool(8) as pool:
        for r in sorted(pool.imap_unordered(job, tasks[::-1]), key=lambda r: r["task"]): print(json.dumps(r))
