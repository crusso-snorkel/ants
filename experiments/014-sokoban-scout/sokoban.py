"""Sokoban development boards: writes sokoban.jsonl and draws the boards to scratch/014/."""
import json, collections
from boards import *
DIRS = ((0, -1), (1, 0), (0, 1), (-1, 0))
OUT = ROOT / "scratch/014"; OUT.mkdir(parents=True, exist_ok=True)

def parts(cells):
    left, n = set(cells), []
    while left:
        q = [left.pop()]
        for x, y in q:
            for a, b in DIRS:
                p = (x + a, y + b)
                if p in left: left.remove(p); q.append(p)
        n.append(q)
    return n

def grid(b):
    """Walls as rows of tiles; crates and goals as lists of tile sets; crates and goals agree by number."""
    k = b.get("mapScale", 4); rows = b["map"]
    wall = [[rows[y // k][x // k] == "#" for x in range(len(rows[0]) * k)] for y in range(len(rows) * k)]
    square = ["####"] * 4; loads = []
    c = [(x * k, y * k) for y, r in enumerate(rows) for x, v in enumerate(r) if v in "$*"]
    g = [(x * k, y * k) for y, r in enumerate(rows) for x, v in enumerate(r) if v in ".*"]
    loads = [(square, list(p), list(q)) for p, q in zip(c, g)] + [(l.get("shape", square), l["start"], l["target"]) for l in b.get("mazeLoads", [])]
    tiles = lambda s, p: {(p[0] + x, p[1] + y) for y, r in enumerate(s) for x, v in enumerate(r) if v == "#"}
    return wall, [(s, tiles(s, p), tiles(s, q)) for s, p, q in loads]

if __name__ == "__main__":
    out = []
    for t in SOKOBAN:
        b = engine(t, "sokoban"); wall, loads = grid(b); h, w = len(wall), len(wall[0])
        floor = {(x, y) for y in range(h) for x in range(w) if not wall[y][x]}
        crates = [c for _, c, _ in loads]; allc = set().union(*crates); goals = set().union(*[g for _, _, g in loads])
        free = floor - allc; areas = parts(free); ants = [tuple(a) for a in b["fixedStarts"]]
        where = [next(i for i, a in enumerate(areas) if s in set(a)) for s in ants]
        touch = lambda c: sum((x + a, y + d) not in floor for x, y in c for a, d in DIRS)
        r = {"task": t, "w": w, "h": h, "floor": len(floor), "wall_pct": round(100 * (1 - len(floor) / (w * h))), "ants": len(ants), "crates": len(loads),
             "sizes": [len(c) for c in crates], "square": [len(c) == 16 and s == ["####"] * 4 for s, c, _ in loads], "kinds": len({"/".join(s) for s, _, _ in loads}),
             "boxes": [f"{len(s[0])}x{len(s)}" for s, _, _ in loads], "crate_wall_sides": [touch(c) for c in crates], "goal_wall_sides": [touch(g) for _, _, g in loads],
             "crate_groups": len(parts(allc)), "goal_groups": len(parts(goals)), "starts_on_goal": len(allc & goals), "areas": sorted(map(len, areas), reverse=True)[:6], "ant_areas": where,
             "starts_seen": sum(max(abs(p[0]-q[0]), abs(p[1]-q[1])) <= 2 for i, p in enumerate(ants) for q in ants[:i]), "shapes": [s for s, _, _ in loads], "keys": sorted(b)}
        out.append(r); print({k: v for k, v in r.items() if k not in ("shapes", "keys")})
        g = [["#" if v else " " for v in r] for r in wall]
        for i, (_, c, q) in enumerate(loads):
            for x, y in q: g[y][x] = chr(97 + i)
            for x, y in c: g[y][x] = chr(65 + i) if (x, y) not in goals else "*"
        for i, (x, y) in enumerate(ants): g[y][x] = str(i)
        (OUT / f"soko{t}.txt").write_text("\n".join("".join(r) for r in g) + "\n")
    print(set(k for r in out for k in r["keys"]))
    with open("sokoban.jsonl", "w") as f: f.writelines(json.dumps(r) + "\n" for r in out)
