#!/usr/bin/env python3
"""End-to-end checks of the solver. Each prints one JSON line per game and exits 1 on any failure.

  check_solver.py maze            maze 1: solved, every belief right, memory under the limit
  check_solver.py faults          maze 1 with failures forced on purpose; it must still be solved
  check_solver.py random [N] [SEED] [CELLS] [crates=2] [odd=1] [pitch=9] [rough=0.1] [TEST_X=V]
                                  N made-up mazes of CELLS x CELLS cells with random starts; failures go to scratch/
  check_solver.py unsupported [SEED]          two crates that touch: no paint, no done(). no room to push: votes for resets, but no done()
  check_solver.py safety TASK...  development tasks: no error, no done(), no paint

maze, faults and safety use the kit engine on port 8080. random starts its own copy of the engine
image on a free port with a synthetic task folder, and removes it afterwards.
"""
import json, pathlib, random, subprocess, sys, tempfile, time
HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import replay
from build import shorten                         # what is tested is what would be uploaded
from run_tasks import request, wait_healthy
KIT = "http://localhost:8080"
SPLITS = json.loads((HERE.parent / "experiments/splits.json").read_text())["families"]
DEVELOPMENT = {t for f in SPLITS.values() for t in f["development"]}

def play(engine, task, defines=(), turns=20000):
    return request(engine, "simulate", {"language": "cpp", "source": shorten(defines=defines)[0], "task": task, "maxTurns": turns, "replay": True}, silence=300)

def report(name, run, board, want_solved=True, votes=False):
    r = replay.check(run, board)
    good = r["positions_wrong"] == r["map_tiles_wrong"] == r["planned_marks_wrong"] == 0 and r["peak_bytes"] <= 1024
    good = good and (run["passed"] if want_solved else run["reason"] == "Turn limit" and (votes or not r["paint_turns"])
                     and set(r["phases"]) <= {"EXPLORE", "HALT"})      # only the other phases can call done()
    print(json.dumps({"case": name, "ok": good, "end": run["reason"], "turns": run["ticks"], **r}), flush=True)
    return good

def board(task):
    assert task in DEVELOPMENT, f"task {task} is held out"
    return json.loads((replay.TASKS / f"{task:03}.json").read_text())

def maze(): return report("maze 1", play(KIT, 1), board(1))

def faults(part=0, parts=1):
    """faults [PART PARTS] runs every PARTS-th case, so that parts can run at the same time."""
    cases = {"a pusher aborts at turn 300": ["TEST_ABORT=300"], "a pusher aborts at turn 470": ["TEST_ABORT=470"],
             "spares stay on the route until a reset": ["TEST_STUBBORN"],
             "ant 5 sleeps until turn 700": ["TEST_LATE=700"],
             "ant 2 finds a map conflict while exploring": ["TEST_CONFLICT=60"], "ant 2 finds a map conflict as a pusher": ["TEST_CONFLICT=330"], "ant 5 sleeps until turn 1600, after the crew has left": ["TEST_LATE=1600"],
             "the first plan fails": ["TEST_NO_ROUTE=1"], "the first three plans fail": ["TEST_NO_ROUTE=3"]}
    cases.update({f"ant 5 sleeps until turn {t}": [f"TEST_LATE={t}"] for t in range(1240, 1540, 25)})
    return all([report(name, play(KIT, 1, d), board(1)) for name, d in list(cases.items())[int(part)::int(parts)]])

def odd_shape(rng, most):
    """Two or three overlapping rectangles in a box of at most `most` tiles, no holes."""
    while True:
        cells = set()
        for _ in range(rng.choice((2, 3))):
            w, h = rng.randint(2, most), rng.randint(2, most)
            x, y = rng.randint(0, most - w), rng.randint(0, most - h)
            cells |= {(x + u, y + v) for u in range(w) for v in range(h)}
        x0, y0 = min(x for x, _ in cells), min(y for _, y in cells)
        cells = {(x - x0, y - y0) for x, y in cells}
        w, h = max(x for x, _ in cells) + 1, max(y for _, y in cells) + 1
        rows = ["".join("#" if (x, y) in cells else "." for x in range(w)) for y in range(h)]
        part, outside = {next(iter(cells))}, {(-1, -1)}
        for grown, inside in ((part, lambda p: p in cells), (outside, lambda p: p not in cells and -1 <= p[0] <= w and -1 <= p[1] <= h)):
            todo = list(grown)
            while todo:
                x, y = todo.pop()
                for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                    if q not in grown and inside(q): grown.add(q); todo.append(q)
        # A side less than four tiles long has no room for four pushers.
        if min(w, h) >= 4 and len(part) == len(cells) and len(outside) + len(cells) == (w + 2) * (h + 2): return rows

def one_by_one(wall, loads):
    """Can the crates go home one after another, each in one go? Looser than the solver's planner: it only
    asks for four free tiles beside the crate at each push, not whether the ants can get there."""
    parts = [[(x, y) for y, r in enumerate(l["shape"]) for x, c in enumerate(r) if c == "#"] for l in loads]
    starts, ends = [tuple(l["start"]) for l in loads], [tuple(l["target"]) for l in loads]
    at = lambda part, p: {(p[0] + x, p[1] + y) for x, y in part}
    same = lambda i, j: parts[i] == parts[j]
    def reach(i, solid):
        goals = {ends[j] for j in range(len(loads)) if same(i, j)}
        todo, seen, found = [starts[i]], {starts[i]}, set()
        while todo:
            p = todo.pop(); body = at(parts[i], p)
            if p in goals: found.add(p)
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                q = (p[0] + dx, p[1] + dy)
                pushers = {(x - dx, y - dy) for x, y in body} - body - solid
                if q not in seen and len(pushers) >= 4 and not at(parts[i], q) & solid: seen.add(q); todo.append(q)
        return found
    def go(left, solid, used):
        if not left: return True
        for i in left:
            rest = left - {i}; blocked = solid.union(*(at(parts[j], starts[j]) for j in rest))
            for g in reach(i, blocked) - used:
                if go(rest, solid | at(parts[i], g), used | {g}): return True
        return False
    return go(frozenset(range(len(loads))), frozenset(wall), frozenset())

def make_maze(rng, cells=4, loads=1, odd=False, pitch=7, shapes=None, rough=0, solvable=True):
    """Corridors between one-tile walls on a grid, a few walls knocked out, crates, goals, 4 ants + 2 per crate.
    rough: share of wall tiles that get a bump beside them."""
    P, size = pitch, pitch * cells + 1
    wall = {(x, y) for x in range(size) for y in range(size) if x % P == 0 or y % P == 0}
    def knock(a, b):
        (x, y), (u, v) = min(a, b), max(a, b)
        if x != u: wall.difference_update((P * u, P * y + k) for k in range(1, P))
        else: wall.difference_update((P * x + k, P * v) for k in range(1, P))
    todo, seen = [(rng.randrange(cells), rng.randrange(cells))], set()
    seen.add(todo[0])
    while todo:
        x, y = todo[-1]
        options = [(x + a, y + b) for a, b in ((0, 1), (1, 0), (0, -1), (-1, 0)) if 0 <= x + a < cells and 0 <= y + b < cells and (x + a, y + b) not in seen]
        if not options: todo.pop(); continue
        c = rng.choice(options); knock((x, y), c); seen.add(c); todo.append(c)
    for _ in range(rng.randrange(cells + 1)):
        x, y = rng.randrange(cells), rng.randrange(cells)
        a, b = rng.choice(((0, 1), (1, 0)))
        if x + a < cells and y + b < cells: knock((x, y), (x + a, y + b))
    for x in range(P, size - 1, P):         # posts with no wall left
        for y in range(P, size - 1, P):
            if not {(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)} & wall: wall.discard((x, y))
    for x, y in sorted(wall):
        if rng.random() < rough:
            q = rng.choice(((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)))
            if 0 < q[0] < size - 1 and 0 < q[1] < size - 1: wall.add(q)
    shapes = shapes or [odd_shape(rng, P - 3) if odd else ["####"] * 4 for _ in range(loads)]
    tiles = lambda shape, at: {(at[0] + x, at[1] + y) for y, r in enumerate(shape) for x, c in enumerate(r) if c == "#"}
    ring = lambda ts: {(x + u, y + v) for x, y in ts for u in (-1, 0, 1) for v in (-1, 0, 1)}
    def put(shape, taken):
        """A place clear of walls and of everything in taken, by one tile."""
        for _ in range(5000):
            at = (rng.randrange(1, size - 5), rng.randrange(1, size - 5)); t = tiles(shape, at)
            if max(max(p) for p in t) < size - 1 and not ring(t) & (wall | taken): return at, t
        return None
    starts, ends, loads = set(), set(), []
    for shape in shapes:
        a = put(shape, starts); b = put(shape, ends | (a[1] if a else set()))
        if not a or not b: return make_maze(rng, cells, len(shapes), odd, pitch, shapes, rough, solvable)
        starts |= a[1]; ends |= b[1]; loads.append({"shape": shape, "start": list(a[0]), "target": list(b[0])})
    if solvable and not one_by_one(wall, loads): return make_maze(rng, cells, len(shapes), odd, pitch, None, rough)
    free = [(x, y) for x in range(size) for y in range(size) if (x, y) not in wall | starts]
    reach, todo = {free[0]}, [free[0]]; free_ = set(free)
    while todo:
        x, y = todo.pop()
        for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if q in free_ and q not in reach: reach.add(q); todo.append(q)
    if len(reach) < 0.9 * len(free) or not all(any((x + a, y + b) in reach for a, b in ((0, 1), (1, 0), (0, -1), (-1, 0))) for x, y in ends): return make_maze(rng, cells, len(shapes), odd, pitch, shapes, rough, solvable)
    ants = 4 + 2 * len(shapes)
    rows = ["".join("#" if (x, y) in wall else " " for x in range(size)) for y in range(size)]
    return {"id": "made-up", "family": "maze", "map": rows, "mapScale": 1, "antCount": ants, "fixedStarts": [list(p) for p in rng.sample(sorted(reach), ants)],
            "mazeLoads": loads}

def made_up(n=40, seed=1, cells=4, *more):
    """more: crates=2 odd=1 pitch=9 rough=0.1 turns=5000, and TEST_X=V for the solver."""
    options = {"crates": 1, "odd": 0, "pitch": 7, "rough": 0.0, "turns": 3000}
    defines = [m for m in more if m.startswith("TEST_")]
    for m in more:
        if m not in defines: k, v = m.split("="); options[k] = type(options[k])(v)
    rng = random.Random(int(seed))
    tasks = [make_maze(rng, int(cells), options["crates"], bool(options["odd"]), options["pitch"], None, options["rough"]) for _ in range(int(n))]
    return play_made_up(" ".join([str(seed), str(cells), *more]), tasks, max(options["turns"], 9500 if defines else 0), defines)

def play_made_up(name, tasks, turns, defines=(), want_solved=True):
    good, took = [], []
    with tempfile.TemporaryDirectory(dir=HERE.parent / "scratch") as tmp:
        folder = pathlib.Path(tmp) / "practice"; folder.mkdir()
        for i, t in enumerate(tasks): (folder / f"m{i}.json").write_text(json.dumps(t))
        (folder / "order.txt").write_text("".join(f"m{i}\n" for i in range(len(tasks))))
        pathlib.Path(tmp).chmod(0o755)
        box = subprocess.run(["docker", "run", "-d", "--rm", "-p", "127.0.0.1::8080", "-e", "TASKS=/probe", "-v", f"{tmp}:/probe:ro",
                              "kit_ants_v0150-engine"], capture_output=True, text=True, check=True).stdout.strip()
        try:
            port = subprocess.run(["docker", "port", box, "8080"], capture_output=True, text=True, check=True).stdout.split(":")[-1].strip()
            engine = f"http://127.0.0.1:{port}"
            assert wait_healthy(engine, 60), "engine did not start"
            for i, t in enumerate(tasks):
                run = play(engine, i + 1, defines, turns=turns)
                good.append(report(f"{name}: maze {i}", run, t, want_solved, votes=i > 0))
                if not good[-1]: (HERE.parent / f"scratch/failed-{name.replace(' ', '-')}-{i}.json").write_text(json.dumps({"task": t, "run": run}))
                took.append(run["ticks"])
        finally: subprocess.run(["docker", "stop", box], capture_output=True)
    solved = sorted(t for t, g in zip(took, good) if g)
    print(json.dumps({"made_up": name, "mazes": len(tasks), "ok": sum(good), "turns_median": solved and solved[len(solved) // 2], "turns_max": solved and solved[-1]}))
    return all(good)

def touching(rng):
    """Two crates side by side look like one crate that fits no goal."""
    while True:
        b = make_maze(rng, 4, 2); (x, y), size = b["mazeLoads"][0]["start"], len(b["map"])
        taken = {(u, v) for v, r in enumerate(b["map"]) for u, c in enumerate(r) if c == "#"} | set(map(tuple, b["fixedStarts"]))
        for dx, dy in ((4, 0), (-4, 0), (0, 4), (0, -4)):
            tiles = {(x + dx + u, y + dy + v) for u in range(4) for v in range(4)}
            if not tiles & taken and all(0 < a < size - 1 and 0 < c < size - 1 for a, c in tiles):
                b["mazeLoads"][1]["start"] = [x + dx, y + dy]; return b

def unsupported(seed=1):
    """Boards that the solver must leave alone: two crates that touch, and crates with no room for four pushers."""
    rng = random.Random(int(seed))
    narrow = [make_maze(rng, 4, 1, False, 7, [shape], 0, False) for shape in (["###"] * 3, ["##", "##"])]
    return play_made_up(f"unsupported {seed}", [touching(rng), *narrow], 15000, (), False)

def safety(*tasks): return all([report(f"task {t}", play(KIT, t), board(t), want_solved=False) for t in map(int, tasks)])

if __name__ == "__main__":
    name, *args = sys.argv[1:] or ["maze"]
    ok = {"maze": maze, "faults": faults, "safety": safety, "unsupported": unsupported}[name](*args) if name != "random" else made_up(*args)
    sys.exit(0 if ok else 1)
