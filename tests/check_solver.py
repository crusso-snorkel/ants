#!/usr/bin/env python3
"""End-to-end checks of the solver. Each prints one JSON line per game and exits 1 on any failure.

  check_solver.py maze            maze 1: solved, every belief right, memory under the limit
  check_solver.py faults          maze 1 with failures forced on purpose; it must still be solved
  check_solver.py random [N] [SEED] [CELLS]   N made-up mazes of 4x4 cells (29x29 tiles) with random starts;
                                  replays of failures go to scratch/
  check_solver.py safety TASK...  development tasks: no error, no done(), no paint

maze, faults and safety use the kit engine on port 8080. random starts its own copy of the engine
image on a free port with a synthetic task folder, and removes it afterwards.
"""
import json, pathlib, random, socket, subprocess, sys, tempfile, time
HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "tools")]
import replay
from build import build
from run_tasks import request, wait_healthy
KIT = "http://localhost:8080"
SPLITS = json.loads((HERE.parent / "experiments/splits.json").read_text())["families"]
DEVELOPMENT = {t for f in SPLITS.values() for t in f["development"]}

def play(engine, task, defines=(), turns=20000):
    return request(engine, "simulate", {"language": "cpp", "source": build(defines), "task": task, "maxTurns": turns, "replay": True}, silence=300)

def report(name, run, board, want_solved=True):
    r = replay.check(run, board)
    good = r["positions_wrong"] == r["map_tiles_wrong"] == 0 and r["peak_bytes"] <= 1024
    good = good and (run["passed"] if want_solved else run["reason"] == "Turn limit" and not r["paint_turns"])
    print(json.dumps({"case": name, "ok": good, "end": run["reason"], "turns": run["ticks"], **r}), flush=True)
    return good

def board(task):
    assert task in DEVELOPMENT, f"task {task} is held out"
    return json.loads((replay.TASKS / f"{task:03}.json").read_text())

def maze(): return report("maze 1", play(KIT, 1), board(1))

def faults():
    cases = {"a pusher aborts at turn 300": ["TEST_ABORT=300"], "a pusher aborts at turn 470": ["TEST_ABORT=470"],
             "spares stay on the route until a reset": ["TEST_STUBBORN"],
             "ant 5 sleeps until turn 700": ["TEST_LATE=700"], "ant 5 sleeps until turn 1600, after the crew has left": ["TEST_LATE=1600"]}
    return all([report(name, play(KIT, 1, d), board(1)) for name, d in cases.items()])

def make_maze(rng, cells=4):
    """Corridors six wide between one-tile walls, a few walls knocked out, one crate, one goal, six ants."""
    size = 7 * cells + 1
    wall = {(x, y) for x in range(size) for y in range(size) if x % 7 == 0 or y % 7 == 0}
    def knock(a, b):
        (x, y), (u, v) = min(a, b), max(a, b)
        if x != u: wall.difference_update((7 * u, 7 * y + k) for k in range(1, 7))
        else: wall.difference_update((7 * x + k, 7 * v) for k in range(1, 7))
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
    for x in range(7, size - 1, 7):         # posts with no wall left
        for y in range(7, size - 1, 7):
            if not {(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)} & wall: wall.discard((x, y))
    square = [(u, v) for u in range(4) for v in range(4)]
    centre = lambda c: (7 * c[0] + 2, 7 * c[1] + 2)
    crate = centre((rng.randrange(cells), rng.randrange(cells)))
    roomy = [(x, y) for x in range(2, size - 5) for y in range(2, size - 5) if (x % 7 == 2 or y % 7 == 2)
             and not any((x + u, y + v) in wall for u in range(-1, 5) for v in range(-1, 5)) and abs(x - crate[0]) + abs(y - crate[1]) > 6]
    goal = rng.choice(roomy)
    free = [(x, y) for x in range(size) for y in range(size) if (x, y) not in wall and (x - crate[0], y - crate[1]) not in square]
    rows = ["".join("#" if (x, y) in wall else " " for x in range(size)) for y in range(size)]
    return {"id": "made-up", "family": "maze", "map": rows, "mapScale": 1, "antCount": 6, "fixedStarts": [list(p) for p in rng.sample(free, 6)],
            "mazeLoads": [{"shape": ["####"] * 4, "start": list(crate), "target": list(goal)}]}

def made_up(n=40, seed=1, cells=4):
    rng, good, turns = random.Random(seed), [], []
    tasks = [make_maze(rng, cells) for _ in range(n)]
    with socket.socket() as s: s.bind(("127.0.0.1", 0)); port = s.getsockname()[1]
    with tempfile.TemporaryDirectory(dir=HERE.parent / "scratch") as tmp:
        folder = pathlib.Path(tmp) / "practice"; folder.mkdir()
        for i, t in enumerate(tasks): (folder / f"m{i}.json").write_text(json.dumps(t))
        (folder / "order.txt").write_text("".join(f"m{i}\n" for i in range(n)))
        pathlib.Path(tmp).chmod(0o755)
        box = subprocess.run(["docker", "run", "-d", "--rm", "-p", f"127.0.0.1:{port}:8080", "-e", "TASKS=/probe", "-v", f"{tmp}:/probe:ro",
                              "kit_ants_v0150-engine"], capture_output=True, text=True, check=True).stdout.strip()
        try:
            engine = f"http://localhost:{port}"
            assert wait_healthy(engine, 60), "engine did not start"
            for i, t in enumerate(tasks):
                run = play(engine, i + 1, turns=3000)
                good.append(report(f"seed {seed} maze {i}", run, t))
                if not good[-1]: (HERE.parent / f"scratch/failed-{cells}-{seed}-{i}.json").write_text(json.dumps(run))
                turns.append(run["ticks"])
        finally: subprocess.run(["docker", "stop", box], capture_output=True)
    solved = sorted(t for t, g in zip(turns, good) if g)
    print(json.dumps({"seed": seed, "mazes": n, "ok": sum(good), "turns_median": solved and solved[len(solved) // 2], "turns_max": solved and solved[-1]}))
    return all(good)

def safety(*tasks): return all([report(f"task {t}", play(KIT, t), board(t), want_solved=False) for t in map(int, tasks)])

if __name__ == "__main__":
    name, *args = sys.argv[1:] or ["maze"]
    ok = {"maze": maze, "faults": faults, "safety": safety}[name](*args) if name != "random" else made_up(*map(int, args))
    sys.exit(0 if ok else 1)
