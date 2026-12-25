"""Piano Movers boards with free pieces, for tests/unit/piano.cpp: development boards 36, 37, 40, 41 and 44, and made-up ones with one piece."""
import math, random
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

def games(seeds, several=()):
    """(name, game) for each. All of the made-up ones from tests/test_units.py can be solved."""
    for t, (shape, start, goal) in KNOWN.items():
        b = board(t); yield f"piano{t}", text(f"piano{t}", 6000, b["map"], b["fixedStarts"], shape, start, goal)
        name = f"piano{t}@quit{150 if t == 36 else 500}"; yield name, text(name, 6000, b["map"], b["fixedStarts"], shape, start, goal)
    for t, (packing, pieces) in SEVERAL.items():
        b = board(t); yield f"piano{t}", many(f"piano{t}", 20000, b["map"], b["fixedStarts"], pieces, packing)
    for seed in several: yield f"several{seed}", many(f"several{seed}", 12000, *made_up_many(seed))
    for seed in seeds: yield f"rooms{seed}", text(f"rooms{seed}", 6000, *made_up(seed, 30, 15 if seed % 4 == 3 else 90))

if __name__ == "__main__":
    import sys
    want = sys.argv[1:]
    for name, t in games(range(200), range(100)):
        if not want or name in want: print(t, end="")
