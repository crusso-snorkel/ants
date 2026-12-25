#!/usr/bin/env python3
"""Runs the solver's own code natively under address and undefined-behaviour sanitizers. No engine needed.

units  the map coder, the memory, odd neighbours, resets, late ants
plan   plans every development maze and replays each push
piano  the geometry and rules of Piano Movers against the kit's own (needs node), whole games with free and pinned pieces, and boards that it must leave alone
short  the program as it is uploaded compiles under the sanitizers, and comes out the same whatever order Python gives its sets
game   whole games: development mazes, big teams, made-up mazes, made-up Sokoban boards, and noise that no memory can hold

  python3 tests/test_units.py [PART PARTS]          every PARTS-th job, so that parts can run at the same time
"""
import concurrent.futures, json, os, pathlib, random, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE)]
import pianos, replay, warehouses
from check_solver import DEVELOPMENT, SPLITS, board, make_maze
MAZES = SPLITS["maze"]["development"]
SANITIZE = ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]

def ways(b):                                        # from the start of each crate to its goal, where the board says so
    return b.get("ways") or [(l["target"][0] - l["start"][0], l["target"][1] - l["start"][1]) for l in b.get("mazeLoads", [])]

def lines(name, b, *more):                          # with a number of turns: for game.cpp
    g = b["rows"] if "rows" in b else replay.crate_rows(b) if more else ["".join(chr(97 + v) for v in r) for r in replay.tiles(b)]; starts = b["fixedStarts"]
    return [" ".join(map(str, (name, len(g[0]), len(g), len(starts), *more))), *g, *(f"{x} {y}" for x, y in starts), *(f"*{x} {y}" for x, y in ways(b) if more)]

def start(task, small=False):
    """A Sokoban board with four starts of our own, drawn from its largest piece of floor, or its smallest."""
    b = board(task); g = replay.tiles(b); pieces = []; left = {(x, y) for y, r in enumerate(g) for x, v in enumerate(r) if v & 5 == 1}
    while left:
        at = [min(left)]; left.discard(at[0])
        for x, y in at:
            for p in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if p in left: left.discard(p); at.append(p)
        pieces.append(at)
    best = (min if small else max)(pieces, key=len)
    b["fixedStarts"] = [list(p) for p in random.Random(task).sample(best, 4)]; return b

def noise(seed, size):
    """Floor with random wall tiles: too much detail for 1,024 bytes."""
    rng = random.Random(seed); b = make_maze(rng, 6)
    rows = [list(r) for r in b["map"]]
    keep = {(x + u, y + v) for l in b["mazeLoads"] for x, y in (l["start"], l["target"]) for u in range(-2, 7) for v in range(-2, 7)} | set(map(tuple, b["fixedStarts"]))
    for y in range(1, len(rows) - 1):
        for x in range(1, len(rows) - 1):
            if (x, y) not in keep and rng.random() < 0.2: rows[y][x] = "#"
    b["map"] = ["".join(r) for r in rows]; return b

def games():
    """(name, board, turns, must it be left alone? None: it cannot be finished, but the others may try)"""
    rng = random.Random(77)
    for t in (1, 3, 4): yield f"maze{t}", board(t), 6000, False
    yield "two", make_maze(rng, 4, 2, True), 6000, False
    yield "three", make_maze(rng, 4, 3), 6000, False
    for team in (4, 5, 11, 20, 30, 34):             # 4 play it as Sokoban; 30 crowd one crate, and need a reset for it; IDs from 30 up give up at once
        b = make_maze(rng, 4); free = [[x, y] for y, r in enumerate(b["map"]) for x, c in enumerate(r) if c == " "
                                       and all(not (0 <= x - l["start"][0] < 4 and 0 <= y - l["start"][1] < 4) for l in b["mazeLoads"])]
        b["fixedStarts"] = rng.sample(free, team); yield f"team{team}", b, 4000, None if team == 34 else False
    # 26 and 27 have to look for more first; 30 does not fit into memory at once, and its crates change their numbers.
    # 28 and 34 are too large for one search: their crates are solved in groups.
    for t in (21, 22, 23, 24, 26, 27, 28, 30, 31, 32, 34): yield f"sokoban{t}", start(t, t == 26), 8000, False
    # Faults in the middle of a plan: one ant is lost, or gives up alone, or nobody has a plan. See unit/game.cpp.
    for t, fault in ((21, "lost1200"), (28, "lost1900"), (21, "quit1250"), (22, "quit1500"), (24, "quit1500"), (28, "quit1800"), (23, "rest1500")):
        yield f"sokoban{t}@{fault}", start(t), 14000, False
    # Every crate is home from the start. Three of them could shut the fourth out of the meeting: it must work without a reset.
    yield "solved", {"rows": ["c" * 12, "cbbbbbbbbbbc"] + ["cbbbBBBBbbbc"] * 4 + ["cbbbbbbbbbbc", "c" * 12], "fixedStarts": [[1, 1], [10, 1], [1, 6], [10, 6]]}, 1200, False
    b = board(26); b["fixedStarts"] = [[13, 22], [15, 20], [16, 20], [16, 24]]  # one of them could shut another out of the meeting
    yield "shutout26", b, 3000, False
    yield "sealed26", start(26), 2500, None        # from the other side of a crate it cannot be done
    for name, b in warehouses.NAMED.items(): yield name, b, 6000, False
    # Crates apart and touching, squares and other shapes, 3 to 7 of them. All of these can be solved, see warehouses.py.
    for seed, *how in MADE_UP:
        made = warehouses.random_board(seed, *how); assert made, f"the generator has no board {seed} {how}"
        yield "-".join(map(str, how + [seed])), made[0], 8000, False
    for seed in (1, 2, 3): yield f"noise{seed}", noise(seed, 6), 2500, None  # they may ask for resets, but never end it together

MADE_UP = [(200, "irr", "hall", 24, 3), (202, "tight", "hall", 24, 3), (30, "tight", "hall", 20, 2), (1, "irr", "hall", 22, 3), (11, "irr", "hall", 22, 3), (15, "tight", "hall", 26, 4),
           (203, "irr", "hall", 28, 4), (202, "far", "cave", 40, 5), (200, "sq", "cave", 44, 5), (0, "sq", "hall", 34, 6), (5, "irr", "hall", 34, 7),
           # In the first two no crate can go home while the others stand still. The next to last takes more than 350 pushes.
           (7019, "tight", "hall", 26, 6), (8077, "irr", "hall", 30, 7), (8043, "irr", "hall", 28, 7), (4, "irr", "cave", 48, 8), (19, "irr", "hall", 34, 8)]

PIANOS = (0, 1, 2, 4, 5, 8, 9, 19, 23, 24, 38, 51, 88)  # seeds for pianos.py. 23 and 51 start askew; 19, 24, 38 and 88 need more than one idea of the piece
SEVERAL = (1, 7, 12, 15, 30)                         # with two or three pieces: in 1 and 7 one can shut another out, and 12, 15 and 30 need more than one idea

def short(tmp):
    """What is wrong with the short program, or nothing. That the names for runs stand for the same tokens is proven in every build."""
    make = "import sys; sys.path.insert(0, sys.argv[1]); from build import shorten; sys.stdout.write(shorten()[0])"
    def text(seed): return subprocess.run([sys.executable, "-c", make, HERE.parent / "tools"], env={**os.environ, "PYTHONHASHSEED": seed}, text=True, capture_output=True, check=True).stdout
    with concurrent.futures.ThreadPoolExecutor(2) as pool: full, again = pool.map(text, "12")
    if full != again: return "it depends on the order of a set"
    program = pathlib.Path(tmp) / "short.cpp"; program.write_text(full)
    r = subprocess.run(["clang++", "-std=c++17", "-w", *SANITIZE, "-D__builtin_wasm_memory_grow(m,p)=(-1L)", "-I", replay.KIT / "services/engine/engine/cpp",
                        "-include", "ants.hpp", "-c", program, "-o", f"{tmp}/short.o"], text=True, capture_output=True)
    if not r.returncode: print(f"short: {len(full.encode())} bytes, compiled under the sanitizers")
    return r.stderr

def run(job):
    kind, tool, text = job
    if kind == "short": wrong = short(tool); return kind, bool(wrong), "", wrong or ""
    try: r = subprocess.run([tool] + ["games"] * (kind in ("pianos", "refused")), input=text, text=True, capture_output=True, timeout=1500)
    except subprocess.TimeoutExpired: return kind, -1, "", f"no end after 1500 seconds: {text[:60]!r}"
    return kind, r.returncode, r.stdout, r.stderr

if __name__ == "__main__":
    assert set(MAZES) <= DEVELOPMENT
    with tempfile.TemporaryDirectory() as tmp, concurrent.futures.ThreadPoolExecutor(6) as pool:
        tools = {n: f"{tmp}/{n}" for n in ("units", "plan", "game", "piano")}
        list(pool.map(lambda n: replay.compile_unit(n, tools[n], *SANITIZE), tools))
        cases = list(games())
        jobs = [("units", tools["units"], ""), ("plan", tools["plan"], "\n".join([str(len(MAZES))] + [l for t in MAZES for l in lines(f"maze{t}", board(t))]) + "\n")]
        jobs.append(("short", tmp, ""))
        jobs.append(("piano", tools["piano"], subprocess.run(["node", HERE / "piano_reference.mjs"], text=True, capture_output=True, check=True).stdout))
        jobs += [("pianos", tools["piano"], text) for _, text in pianos.games(PIANOS, SEVERAL)]
        jobs += [("refused", tools["piano"], pianos.many(name, 3000, *b)) for name, *b in pianos.refused()]
        jobs += [("game", tools["game"], "\n".join(["1"] + lines(n, b, turns)) + "\n") for n, b, turns, _ in cases]
        part, parts = map(int, sys.argv[1:3]) if len(sys.argv) > 1 else (0, 1); jobs = jobs[part::parts]
        bad = 0; alone = {n: l for n, _, _, l in cases}
        for kind, code, out, err in pool.map(run, jobs):
            print(out, end="")
            wrong = code != 0
            if kind == "game" and not wrong:
                name, solved, turns, peak, paints, dones, epochs, asked, *_ = out.split()
                wrong = {True: (solved, paints, dones, asked) != ("0",) * 4, False: solved != "1", None: solved == "1"}[alone[name]]
            if kind == "pianos" and not wrong: wrong = out.split()[2] != "1"
            if kind == "refused" and not wrong: wrong = out.split()[5:9] != ["0"] * 4  # paint, done(), resets, moves
            if wrong: bad += 1; print(f"FAILED {kind}: {out[-300:]} {err[-1500:]}")
        print("ok" if not bad else f"{bad} failed"); sys.exit(bool(bad))
