"""Piano Movers boards with free pieces, for tests/unit/piano.cpp: development boards 36, 37, 40, 41, 44 and 46 to 50, and made-up ones with one piece."""
import json, math, pathlib, random
from check_solver import board
KNOWN = {36: (["#########"] * 3, (7, 9, 90), (21, 9, 0)), 37: (["########"] * 2 + ["##......"] * 2, (9, 33, 90), (57, 8, 0))}  # shape, start, goal

def footprint(shape, pose):
    x0, y0, a = pose; w, h = len(shape[0]), len(shape); c, s = (round(f(math.radians(a)) * 1e6) for f in (math.cos, math.sin)); r = (w + h) // 2 + 1
    return {(x0 + x, y0 + y) for y in range(-r, r + 1) for x in range(-r, r + 1)
            for u, v in [((x * c + y * s + 500000 * w) // 1000000, (y * c - x * s + 500000 * h) // 1000000)] if 0 <= u < w and 0 <= v < h and shape[v][u] == "#"}

SHAPES = [["####"] * 4, ["#######"] * 3, ["########"] * 4, ["####....", "####....", "########", "########"], ["#########", "#########", "...###..."], ["######"] * 5, ["##..", "##..", "##..", "####", "####"],
          ["##########"] * 2, ["##....##", "##....##", "########", "########"], ["...####", "...####", "#######", "####..."]]

def made_up(seed, size=30, turns=90):
    """Rooms with doors that are wide enough for the piece one way round; the start and the goal are anywhere, the start off the walls and turned by a multiple of turns degrees."""
    rng = random.Random(seed)
    while True:
        shape = rng.choice(SHAPES); narrow = min(len(shape), len(shape[0])); w, h = size + rng.randint(0, 12), size - 6 + rng.randint(0, 8)
        g = [["#" if x in (0, w - 1) or y in (0, h - 1) else " " for x in range(w)] for y in range(h)]
        for down in rng.sample((0, 1), rng.randint(1, 2)):  # a wall across, two thick
            at = rng.randint(11, (w if down else h) - 12) if (w if down else h) > 24 else (w if down else h) // 2; door = narrow + rng.randint(2, 5); lo = rng.randint(1, (h if down else w) - 1 - door)
            for i in range(1, (h if down else w) - 1):
                for t in (0, 1):
                    if not lo <= i < lo + door: g[i if down else at + t][at + t if down else i] = "#"
        free = {(x, y) for y in range(h) for x in range(w) if g[y][x] == " "}
        def pose(turns, room=0):                       # room: so many tiles to all walls
            for _ in range(200):
                p = (rng.randrange(w), rng.randrange(h), rng.randrange(0, 360, turns))
                if {(x + u, y + v) for x, y in footprint(shape, p) for u in range(-room, room + 1) for v in range(-room, room + 1)} <= free: return p
        start, goal = pose(turns, 2), pose(90)
        if not start or not goal or abs(start[0] - goal[0]) + abs(start[1] - goal[1]) < 8: continue
        open_ = free - footprint(shape, start); todo = [min(open_)]; seen = set(todo)
        for x, y in todo:
            for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if q in open_ and q not in seen: seen.add(q); todo.append(q)
        if len(seen) < len(open_): continue            # all ants must be able to meet
        return ["".join(r) for r in g], [list(p) for p in rng.sample(sorted(open_), 4)], shape, start, goal

def made_up_many(seed, size=34):
    """Two or three pieces in two rooms with a wide door: starts well apart, goals that may touch each other but no start."""
    rng = random.Random(seed)
    while True:
        w, h = size + rng.randint(0, 10), size - 8 + rng.randint(0, 8); at, door = rng.randint(13, w - 14), rng.randint(8, 12); lo = rng.randint(1, h - 1 - door)
        g = [["#" if x in (0, w - 1) or y in (0, h - 1) or (x in (at, at + 1) and not lo <= y < lo + door) else " " for x in range(w)] for y in range(h)]
        free = {(x, y) for y in range(h) for x in range(w) if g[y][x] == " "}; pieces = []
        around = lambda t, room: {(x + u, y + v) for x, y in t for u in range(-room, room + 1) for v in range(-room, room + 1)}
        def pose(shape, room, left):
            for _ in range(200):
                p = (rng.randrange(w), rng.randrange(h), rng.randrange(0, 360, 90))
                if around(footprint(shape, p), room) <= left: return p
        left = set(free); shapes = [rng.choice(SHAPES) for _ in range(rng.randint(2, 3))]; starts = []
        for s in shapes:
            starts.append(pose(s, 2, left))
            if starts[-1]: left -= footprint(s, starts[-1])
        if None in starts: continue
        taken = free - left; goals = []; left = free - around(taken, 1)
        for s in shapes:
            goals.append(pose(s, 0, left))
            if goals[-1]: left -= footprint(s, goals[-1])
        if None in goals: continue
        return ["".join(r) for r in g], [list(p) for p in rng.sample(sorted(free - taken), 4)], list(zip(shapes, starts, goals))

def many(name, turns, rows, starts, pieces, packing=0):  # pieces: (shape, start, goal)
    n = lambda p: " ".join(map(str, p))
    return "\n".join([f"{name} {len(rows[0])} {len(rows)} {len(starts)} {turns}", *rows, *map(n, starts), f"{len(pieces)} {packing}",
                      *(l for shape, start, goal in pieces for l in (f"{len(shape[0])} {len(shape)}", *shape, n(start), n(goal)))]) + "\n"
def text(name, turns, rows, starts, *piece): return many(name, turns, rows, starts, [piece])

ELL = ["########"] * 2 + ["##......"] * 2
SEVERAL = {40: (0, [(["###", "###", "##.", "##.", "###", "###"], (5, 10, 0), (14, 10, 0)), (["##", "##"], (11, 10, 0), (16, 10, 0)), (["###", "###", ".##", ".##", "###", "###"], (28, 11, 90), (17, 10, 0))]),
           41: (1, [(ELL, (29, 58, 270), (12, 64, 270)), (ELL, (15, 43, 90), (14, 59, 0)), (ELL, (30, 12, 90), (19, 61, 90)), (ELL, (15, 26, 90), (17, 66, 180))]),
           44: (1, [(ELL, (64, 9, 90), (16, 12, 0)), (["####", "####", "##..", "##..", "####", "####"], (47, 16, 0), (16, 15, 0)), (["########"] * 2 + ["..##...."] * 2, (29, 23, 0), (19, 14, 90)),
                    (["##...."] * 4 + ["######"] * 2, (6, 27, 0), (15, 17, 0)), (["####.."] * 2 + ["..##.."] * 2 + ["..####"] * 2, (26, 7, 0), (19, 17, 0))])}

PINNED, MIRRORED = (46, 47, 48, 49, 50), ((46, 2), (46, 5), (46, 7), (47, 6), (47, 7), (48, 1), (48, 4), (48, 5), (49, 1), (49, 2), (49, 3), (49, 4), (49, 7), (50, 3), (50, 4))  # their pieces are listed with experiment 014, the pinned ones without a goal
def pinned(task):
    scout = pathlib.Path(__file__).resolve().parent.parent / "experiments/014-sokoban-scout/piano.jsonl"
    return [(p["shape"], p["start"], (0, 0, -1) if p["pinned"] else p["goal"]) for b in map(json.loads, scout.open()) if b["task"] == task for p in b["pieces"]]

def mirrored(name, turns, rows, starts, pieces, how):
    """The same board mirrored: how is 1 left to right + 2 upside down + 4 at the diagonal. An odd number of these turns every diagram over, too: it is mirrored itself then, or the piece would cover
    other tiles at 30 degrees, although not at the start. Of all that covers the start and the goal, the one that stays like the first at every angle, or the nearest to that (the middle between two tiles may be the other one now)."""
    w, h = max(map(len, rows)), len(rows); rows = [r.ljust(w) for r in rows]; odd = bin(how).count("1") & 1
    def to(x, y):
        x, y = w - 1 - x if how & 1 else x, h - 1 - y if how & 2 else y
        return (y, x) if how & 4 else (x, y)
    def tiles_at(shape, p, k): return footprint(shape, (*p[:2], (p[2] + 15 * k) % 360))
    def pose(shape, new, p):                           # (angles at which it is not the same, not the same middle, pose)
        want = [{to(*q) for q in tiles_at(shape, p, -k if odd else k)} for k in range(24)]; x, y = to(*p[:2])
        fits = [q for a in range(0, 360, 15) for u in (0, 1, -1) for v in (0, 1, -1) for q in [(x + u, y + v, a)] if footprint(new, q) == want[0]]
        return min(((sum(tiles_at(new, q, k) != want[k] for k in range(24)), q[:2] != (x, y), q) for q in fits), default=None)
    def move(shape, start, goal):
        found = []
        for new in ([r[::-1] for r in shape], shape) if odd else (shape,):
            a, b = pose(shape, new, start), goal[2] < 0 or pose(shape, new, goal)
            if a and b: found.append((a[:2], new, a[2], goal if b is True else b[2]))
        return min(found, key=lambda f: f[0])[1:]
    tiles = {to(x, y): rows[y][x] for y in range(h) for x in range(w)}; W, H = (h, w) if how & 4 else (w, h)
    return name, turns, ["".join(tiles[x, y] for x in range(W)) for y in range(H)], [to(*p) for p in starts], [move(*p) for p in pieces]

def hall(w, h, *walls):                            # walls: (x, y, w, h, tile) in it
    g = [["#" if x in (0, w - 1) or y in (0, h - 1) else " " for x in range(w)] for y in range(h)]
    for x, y, a, b, c in walls:
        for v in range(y, y + b): g[v][x:x + a] = c * a
    return ["".join(r) for r in g]

def synthetic():
    """(name, rows, starts, pieces): one little board for each thing that a planner must not take for granted."""
    pin, gate, four, five, three, bar = (0, 0, -1), [".....######"], ["####"] * 4, ["#####"] * 5, ["###"] * 3, ["#" * 9] * 3
    row = lambda y: [[2, y], [3, y], [4, y], [5, y]]; two = hall(40, 16, (20, 1, 1, 4, "#"), (20, 11, 1, 4, "#")); beside = (gate, (32, 12, 90), pin)
    # Two that must pass each other in a bay, without a pinned piece anywhere; and one that is at home, but in the door that the other has to go through.
    yield "bay", hall(40, 13, (1, 1, 38, 5, "#"), (12, 1, 8, 5, " ")), [[8, 8], [9, 8], [8, 9], [9, 9]], [(four, (5, 9, 0), (33, 9, 0)), (["#####"] * 4, (32, 9, 0), (6, 9, 0))]
    yield "cork", hall(42, 16, (20, 1, 2, 4, "#"), (20, 11, 2, 4, "#")), row(13), [(four, (9, 7, 0), (35, 5, 0)), (four, (21, 7, 0), (21, 7, 0))]
    # One goal is in sight and the other behind a gate; and a part of the only goal can be seen past the gate.
    yield "tworooms", two, row(13), [(five, (5, 9, 0), (14, 12, 0)), (three, (10, 8, 0), (28, 8, 0)), (gate, (20, 5, 90), pin)]
    yield "peek", two, row(13), [(five, (8, 7, 0), (23, 7, 0)), (gate, (20, 5, 90), pin)]
    # Askew at the start or in the end, next to another piece.
    yield "askew-start", hall(36, 20), row(17), [(bar, (9, 8, 15), (26, 8, 0)), beside]
    yield "askew-goal", hall(36, 20), row(17), [(bar, (9, 8, 0), (26, 8, 30)), beside]
    yield "askew-two", hall(40, 20), row(17), [(bar, (9, 8, 30), (30, 5, 0)), (["##.."] * 3 + ["####"] * 2, (20, 8, 0), (30, 13, 90))]
    # A fifth ant in a room at the edge, and in one so large that it sees nothing of the others.
    yield "fifth-edge", hall(36, 24, (1, 9, 3, 1, "#"), (3, 9, 1, 6, "#"), (1, 14, 3, 1, "#")), [[9, 18], [10, 18], [9, 19], [10, 19], [1, 11]], [(five, (8, 5, 0), (28, 18, 0)), (gate, (32, 3, 90), pin)]
    yield "fifth-empty", hall(40, 24, (1, 14, 9, 1, "#"), (9, 14, 1, 9, "#")), [[14, 18], [15, 18], [14, 19], [15, 19], [4, 19]], [(five, (8, 5, 0), (28, 18, 0))]
    yield "fifth-far", hall(60, 24, (5, 1, 1, 5, "#"), (1, 5, 4, 1, "#")), [[8, 8], [9, 8], [8, 9], [9, 9], [2, 2]], [(five, (14, 8, 0), (52, 18, 0))]

def refused():
    """Boards of kinds that the solver does not know yet: nobody may push, paint or ask for a reset. Small pieces that touch where no goal shows how to cut them, and bars that begin askew without a wall to hang in."""
    square, three, gate = ["#" * 5] * 5, ["###"] * 3, [".....######"]; pin = (0, 0, -1)
    yield "touching", hall(40, 16), [[2, 13], [3, 13], [4, 13], [5, 13]], [(square, (5, 6, 0), (34, 6, 0)), (three, (12, 6, 0), (20, 3, 0)), (["##"] * 2, (15, 6, 0), (20, 6, 0)), (gate, (26, 2, 90), pin)]
    yield "askew", hall(30, 20), [[2, 17], [3, 17], [4, 17], [5, 17]], [(square, (5, 6, 0), (24, 6, 0)), ([".########"], (15, 12, 315), pin)]

def games(seeds, several=()):
    """(name, game) for each. All of the made-up ones from tests/test_units.py can be solved."""
    for t, (shape, start, goal) in KNOWN.items():
        b = board(t); yield f"piano{t}", text(f"piano{t}", 6000, b["map"], b["fixedStarts"], shape, start, goal)
        name = f"piano{t}@quit{150 if t == 36 else 500}"; yield name, text(name, 6000, b["map"], b["fixedStarts"], shape, start, goal)
    for t, (packing, pieces) in SEVERAL.items():
        b = board(t); yield f"piano{t}", many(f"piano{t}", 20000, b["map"], b["fixedStarts"], pieces, packing)
    for t in PINNED: b = board(t); yield f"piano{t}", many(f"piano{t}", 20000, b["map"], b["fixedStarts"], pinned(t))
    # Mirrored, other hinges are the likely ones, and other gates open first.
    for t, how in MIRRORED: b = board(t); yield f"piano{t}-{how}", many(*mirrored(f"piano{t}-{how}", 20000, b["map"], b["fixedStarts"], pinned(t), how))
    # Here half a plan was followed by its reverse, again and again.
    b = board(40); yield "piano40-3", many(*mirrored("piano40-3", 6000, b["map"], b["fixedStarts"], SEVERAL[40][1], 3))
    for name, *b in synthetic(): yield name, many(name, 6000, *b)
    # Two small ones that touch: the goals show how to cut them, and only the large one can push them.
    square, three = ["#" * 5] * 5, ["###"] * 3
    yield "touching", many("touching", 6000, ["#" * 40] + ["#" + " " * 38 + "#"] * 20 + ["#" * 40], [[2, 13], [3, 13], [4, 13], [5, 13]], [(square, (5, 6, 0), (34, 10, 0)), (three, (12, 6, 0), (20, 6, 0)), (three, (12, 9, 0), (16, 9, 0)), ([".....######"], (37, 7, 270), (0, 0, -1))])
    for seed in several: yield f"several{seed}", many(f"several{seed}", 12000, *made_up_many(seed))
    for seed in seeds: yield f"rooms{seed}", text(f"rooms{seed}", 6000, *made_up(seed, 30, 15 if seed % 4 == 3 else 90))

if __name__ == "__main__":
    import sys
    want = sys.argv[1:]
    for name, t in games(range(200), range(100)):
        if not want or name in want: print(t, end="")
