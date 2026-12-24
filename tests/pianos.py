"""Piano Movers boards with one free piece, for tests/unit/piano.cpp: development boards 36 and 37, and made-up ones."""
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

def text(name, turns, rows, starts, shape, start, goal):
    n = lambda p: " ".join(map(str, p))
    return "\n".join([f"{name} {len(rows[0])} {len(rows)} {len(starts)} {turns}", *rows, *map(n, starts), f"{len(shape[0])} {len(shape)}", *shape, n(start), n(goal)]) + "\n"

def games(seeds):
    """(name, game) for each. All of the made-up ones from tests/test_units.py can be solved."""
    for t, (shape, start, goal) in KNOWN.items():
        b = board(t); yield f"piano{t}", text(f"piano{t}", 6000, b["map"], b["fixedStarts"], shape, start, goal)
        name = f"piano{t}@quit{150 if t == 36 else 500}"; yield name, text(name, 6000, b["map"], b["fixedStarts"], shape, start, goal)
    for seed in seeds: yield f"rooms{seed}", text(f"rooms{seed}", 6000, *made_up(seed, 30, 15 if seed % 4 == 3 else 90))

if __name__ == "__main__":
    import sys
    want = sys.argv[1:]
    for name, t in games(range(200)):
        if not want or name in want: print(t, end="")
