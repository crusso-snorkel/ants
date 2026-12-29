#!/usr/bin/env python3
"""Made-up Sokoban boards, played natively by tests/unit/game.cpp. No engine and no practice task needed.

  python3 tests/warehouses.py                            the named boards
  python3 tests/warehouses.py KIND STYLE SIZE CRATES FROM TO [WANT=apart|touch] [TURNS=20000] [SECONDS=60] [JOBS=4] [GAME=file]

KIND: sq (squares of 4 x 4), irr (10 to 12 tiles in 4 x 4, goals close together), far (the same, goals anywhere), hole (hollow, 4 to 6 across),
tight (the same, goals closer and fewer pulls, so that crates and goals touch more often). STYLE: hall, cave.
Every random board can be solved: it begins with the crates at home, and four ants pull them away, by the rules.
The seeds FROM to TO-1 give a board each. WANT keeps those whose crates touch at the start, or do not.
"""
import concurrent.futures, pathlib, random, subprocess, sys, tempfile, time
sys.path[:0] = [str(pathlib.Path(__file__).resolve().parent)]
import replay
D = ((0, -1), (1, 0), (0, 1), (-1, 0))
box = lambda w, h: [(x, y) for y in range(h) for x in range(w)]
SQUARE = box(4, 4)
ELL = [(0, y) for y in range(6)] + [(x, y) for x in range(1, 5) for y in (4, 5)]
RING = [(x, y) for x, y in SQUARE if {x, y} & {0, 3}]
FRAME = [(x, y) for x, y in box(6, 6) if {x, y} & {0, 5}]
ARCH = [(x, y) for x, y in box(8, 6) if y < 2 or x < 2 or x > 5]
TEE = [(x, y) for x in range(6) for y in (0, 1)] + [(x, y) for x in (2, 3) for y in (2, 3, 4)]
AITCH = [(x, y) for x, y in box(10, 6) if x < 2 or x > 7 or y in (2, 3)]
WIDE = [(x, y) for x, y in box(8, 8) if {x, y} & {0, 7}]
at = lambda shape, x, y: {(x + u, y + v) for u, v in shape}

def draw(w, h, crates, goals, starts, free=None):
    """The board as unit/game.cpp reads it. crates, goals: (shape, x, y). free: floor, or all but the border."""
    free = free or {(x, y) for x in range(1, w - 1) for y in range(1, h - 1)}
    own = {p: i for i, c in enumerate(crates) for p in at(*c)}; pads = {p for g in goals for p in at(*g)}
    assert len(own) == sum(len(c[0]) for c in crates) and set(own) | pads <= free and not set(own) & set(map(tuple, starts))
    return {"rows": ["".join(chr(65 + 2 * own[p] + (p in pads)) if p in own else "c" if p not in free else "j" if p in pads else "b" for p in ((x, y) for x in range(w))) for y in range(h)], "fixedStarts": [list(p) for p in starts],
            "ways": [(g[1] - c[1], g[2] - c[2]) for c, g in zip(crates, goals)]}

def patches(cells):
    left, n = set(cells), 0
    while left:
        n += 1; todo = [left.pop()]
        for x, y in todo:
            for a, b in D:
                if (x + a, y + b) in left: left.discard((x + a, y + b)); todo.append((x + a, y + b))
    return n

def reach(start, walls, free):
    seen, todo = {start}, [start]
    for x, y in todo:
        for a, b in D:
            p = (x + a, y + b)
            if p in free and p not in walls and p not in seen: seen.add(p); todo.append(p)
    return seen

def piece(rng):                                    # 10 to 12 tiles, 4 across both ways
    while True:
        s, n = {(1, 1)}, rng.randint(10, 12)
        while len(s) < n:
            x, y = rng.choice(sorted(s)); a, b = rng.choice(D)
            if 0 <= x + a < 4 and 0 <= y + b < 4: s.add((x + a, y + b))
        if {x for x, _ in s} == {y for _, y in s} == {0, 1, 2, 3}: return sorted(s)

def hollow(rng):                                   # a frame one tile thick around a hole, sometimes with a corner tile inside filled
    w, h = rng.randint(4, 6), rng.randint(4, 6)
    return [(x, y) for x, y in box(w, h) if x in (0, w - 1) or y in (0, h - 1) or ((x, y) == (1, 1) and w * h > 16 and rng.random() < 0.5)]

def floor(rng, size, style):
    if style == "hall":
        free = {(x, y) for x in range(1, size - 1) for y in range(1, size - 1)}
        for _ in range(size // 4): free -= at(box(rng.randint(1, 4), rng.randint(1, 4)), rng.randint(1, size - 4), rng.randint(1, size - 4))
        return free
    free, cx, cy, last = set(), size // 2, size // 2, size - 1
    for _ in range(size // 4 + 3):                 # rooms, joined by corridors six wide
        w, h = rng.randint(6, 10), rng.randint(6, 10); x, y = rng.randint(1, last - w), rng.randint(1, last - h)
        free |= at(box(w, h), x, y)
        free |= {(a, b) for a in range(min(x, cx), min(last, max(x, cx) + 6)) for b in range(y, min(last, y + 6))}
        free |= {(a, b) for b in range(min(y, cy), min(last, max(y, cy) + 6)) for a in range(cx, min(last, cx + 6))}
        cx, cy = x, y
    return free

def random_board(seed, kind, style, size, k):
    """(board, crates touch?, goals touch?), or None if nothing comes of this seed."""
    rng = random.Random(f"{seed} {kind} {style} {size} {k}")
    for _ in range(100):
        free = floor(rng, size, style); shapes = [SQUARE if kind == "sq" else hollow(rng) if kind == "hole" else piece(rng) for _ in range(k)]
        gx, gy = rng.choice(sorted(free)); spread = {"far": size, "tight": 4 + k // 2}.get(kind, 7); pos, used = [], set()
        for s in shapes:
            for _ in range(300):
                p = gx + rng.randint(-spread, spread), gy + rng.randint(-spread, spread); t = at(s, *p)
                if t <= free and not t & used: pos.append(p); used |= t; break
        if len(pos) < k or not free - used: continue
        home = list(pos); crew = reach(rng.choice(sorted(free - used)), used, free)
        for _ in range((5 if kind == "tight" else 60) * k):                    # pull one crate some steps, if all four are together afterwards
            i, (a, b), steps, n = rng.randrange(k), rng.choice(D), rng.randint(2, 10), 0
            me = at(shapes[i], *pos[i]); others = set().union(*(at(shapes[j], *pos[j]) for j in range(k) if j != i))
            side = sorted((x + a, y + b) for x, y in me if (x + a, y + b) not in me and (x + 2 * a, y + 2 * b) not in me); side = [p for p in side if p in crew]  # not in a gap: the crate would run over it
            if len(side) < 4: continue
            first = rng.randrange(len(side) - 3); team = side[first:first + 4]; p = pos[i]
            while n < steps:
                q = p[0] + a, p[1] + b; new = at(shapes[i], *q); back = [(x + a, y + b) for x, y in team]
                if not new <= free or new & others or any(t not in free or t in others or t in new for t in back): break
                p, team, n = q, back, n + 1
            area = reach(team[0], others | at(shapes[i], *p), free)
            if n and set(team) <= area: pos[i], crew = p, area
        if len(crew) < 30 or any(p == q for p, q in zip(pos, home)): continue
        cells = set().union(*(at(s, *p) for s, p in zip(shapes, pos)))
        return (draw(size, size, [(s, *p) for s, p in zip(shapes, pos)], [(s, *p) for s, p in zip(shapes, home)], rng.sample(sorted(crew), 4), free),
                patches(cells) < k, patches(used) < k)

CORNER = [(1, 1), (2, 1), (1, 2), (2, 2)]
def posts(shape, x, y, dx, dy, keep):
    """Walls on all places outside from which to push the crate in this direction, but for those with these numbers along its side."""
    here = at(shape, x, y); side = sorted((a - dx, b - dy) for a, b in here if not any((a - i * dx, b - i * dy) in here for i in range(1, 24)))
    return {p for i, p in enumerate(side) if i not in keep}
def shutters(squares):
    """A hall, with squares in alcoves beside it and a room at its end where two crates have to change places. Every square is home with one
    short push, and shuts the hall for good: first the two, then the squares from the far end to the near one."""
    free, crates, goals = at(box(3 + 8 * squares, 4), 1, 8), [], []
    for x in range(5, 5 + 8 * squares, 8): free |= at(box(5, 6), x - 1, 2); crates.append((SQUARE, x, 3)); goals.append((SQUARE, x, 8))
    x = 4 + 8 * squares; one, two = box(4, 2) + [(0, 2), (1, 2), (0, 3), (1, 3)], box(4, 2) + [(2, 2), (3, 2), (2, 3), (3, 3)]
    return draw(x + 27, 17, crates + [(one, x + 5, 5), (two, x + 17, 5)], goals + [(one, x + 17, 5), (two, x + 5, 5)], [(1, 8), (2, 8), (1, 9), (2, 9)], free | at(box(26, 14), x, 2))
def plug():
    """A square shuts the pocket that it belongs into, so nobody ever sees all of the goal."""
    return draw(14, 15, [(SQUARE, 5, 7)], [(SQUARE, 5, 4)], [(1, 10), (12, 10), (3, 13), (9, 12)], at(box(4, 5), 5, 3) | at(box(12, 6), 1, 8))
def gap():
    """A square at home and one that comes to stand right beside it. Between them are goals that nobody can see before the push."""
    return draw(24, 16, [(SQUARE, 6, 3), (SQUARE, 11, 3)], [(SQUARE, 6, 3), (SQUARE, 10, 3)], [(1, 9), (3, 10), (17, 4), (20, 9)], at(box(22, 4), 1, 3) | at(box(22, 5), 1, 9) | at(box(9, 2), 1, 7) | at(box(6, 2), 16, 7))
NAMED = {                                          # name: board
    "touching-ell-tee": draw(34, 24, [(ELL, 5, 5), (TEE, 10, 8)], [(ELL, 5, 15), (TEE, 22, 15)], CORNER),
    "touching-square-ell": draw(34, 24, [(SQUARE, 5, 5), (ELL, 9, 4)], [(SQUARE, 5, 15), (ELL, 22, 15)], CORNER),
    "goals-touch-only": draw(34, 24, [(ELL, 5, 5), (TEE, 13, 5)], [(ELL, 20, 14), (TEE, 25, 16)], CORNER),
    "both-touch": draw(34, 24, [(ELL, 5, 5), (TEE, 10, 8)], [(ELL, 22, 14), (TEE, 23, 9)], CORNER),
    "solid-5x5": draw(24, 18, [(box(5, 5), 6, 5)], [(box(5, 5), 14, 9)], CORNER),      # nobody can see its middle
    "bar-8x4": draw(28, 20, [(box(8, 4), 6, 5)], [(box(8, 4), 14, 12)], CORNER),       # looks like two squares
    "two-squares-as-bar": draw(28, 20, [(SQUARE, 6, 5), (SQUARE, 10, 5)], [(SQUARE, 14, 12), (SQUARE, 18, 12)], CORNER),
    # Two squares, one above the other, and goals under both: some of the goal tiles are under crate that nobody sees.
    "goals-under-crates": draw(28, 24, [(SQUARE, 14, 3), (SQUARE, 15, 7)], [(SQUARE, 14, 4), (SQUARE, 5, 15)], CORNER),
    # The goals are behind the crate and come into sight only when it has been pushed too far: that takes a reset, and a memory of them.
    "goals-behind-a-crate": draw(16, 6, [(SQUARE, 3, 1)], [(SQUARE, 10, 1)], CORNER),
    "against-a-wall": draw(24, 14, [(box(5, 4), 6, 1)], [(box(5, 4), 15, 1)], CORNER),  # two of its tiles are out of sight
    # Hollow: only from outside can anyone push, never from the hole.
    "ring-4x4": draw(24, 18, [(RING, 6, 5)], [(RING, 14, 9)], CORNER),
    "frame-6x6": draw(30, 24, [(FRAME, 5, 5)], [(FRAME, 18, 12)], CORNER),
    # The mouth of the arch is shut by a square that is at home in a niche and cannot move.
    "arch": draw(34, 18, [(ARCH, 6, 5), (SQUARE, 8, 11)], [(ARCH, 20, 5), (SQUARE, 8, 11)], CORNER, at(box(32, 10), 1, 1) | at(SQUARE, 8, 11)),
    # Behind the long crate stand two pillars: only the four at one end can push it.
    "bar-12x4-end": draw(18, 22, [(box(12, 4), 3, 12)], [(box(12, 4), 3, 4)], [(3, 18), (4, 18), (5, 18), (6, 18)], at(box(13, 17), 3, 2) - {(7, 16), (10, 16)}),
    # The four places are a lane one tile wide, open at both ends; from one end to the other it is a walk of 80 tiles.
    "long-way-round": draw(36, 30, [(SQUARE, 10, 5)], [(SQUARE, 20, 5)], CORNER,
                           at(box(8, 3), 1, 1) | at(box(1, 9), 9, 1) | at(box(22, 4), 10, 5) | at(box(1, 18), 9, 9) | at(box(25, 1), 9, 26) | at(box(1, 21), 33, 5) | at(box(2, 1), 32, 5)),
    # Nowhere 3 x 3 tiles for a meeting, neither at first nor after the pushes.
    "small-pocket": draw(12, 18, [(box(1, 4), 6, 4), (box(1, 4), 6, 10)], [(box(1, 4), 7, 4), (box(1, 4), 7, 10)], [(4, 4), (5, 4), (4, 5), (5, 5)],
                         at(box(1, 11), 5, 3) | at(box(1, 2), 4, 4) | at(box(2, 4), 6, 4) | at(box(2, 4), 6, 10)),
    # What is easiest to bring home shuts out the rest. The planner has to learn that from a dead end, not from trying every order.
    "four-shutters": shutters(4), "five-shutters": shutters(5),
    # Many places to push from, and four of them open, but no four neighbours: pillars stand on the others. The lane fits the crate, so it can go only one way.
    "bar-with-pillars": draw(16, 24, [(box(12, 3), 2, 6)], [(box(12, 3), 2, 16)], CORNER, at(box(14, 22), 1, 1) - posts(box(12, 3), 2, 6, 0, 1, {0, 3, 8, 11})),
    "aitch-with-pillars": draw(14, 26, [(AITCH, 2, 6)], [(AITCH, 2, 17)], CORNER, at(box(12, 24), 1, 1) - posts(AITCH, 2, 6, 0, 1, {0, 1, 8, 9})),
    "frame-with-pillars": draw(12, 26, [(WIDE, 2, 6)], [(WIDE, 2, 16)], CORNER, at(box(10, 24), 1, 1) - posts(WIDE, 2, 6, 0, 1, {0, 2, 5, 7})),
    # The same with a crate that is at home in a niche and cannot move, instead of pillars.
    "frame-behind-a-square": draw(32, 18, [(WIDE, 6, 5), (SQUARE, 2, 7)], [(WIDE, 20, 5), (SQUARE, 2, 7)], CORNER, at(box(4, 5), 1, 1) | at(box(4, 5), 1, 12) | at(box(27, 10), 4, 4) | at(SQUARE, 2, 7)),
    # Four and four change places: every goal is under another crate, so no crate can go home while the others stand still. More than 300 pushes.
    "eight-change-places": draw(58, 26, [(ELL, x, y) for x in (4, 13) for y in (4, 14)] + [(TEE, x, y) for x in (40, 49) for y in (4, 14)],
                                [(ELL, x, y) for x in (40, 49) for y in (4, 14)] + [(TEE, x, y) for x in (4, 13) for y in (4, 14)], CORNER),
    # All that is in sight is at home, but the crate stands in the only door to another room.
    "home-crate-hides-room": draw(34, 18, [(SQUARE, 9, 4), (SQUARE, 20, 9)], [(SQUARE, 9, 4), (SQUARE, 25, 9)], CORNER,
                                  at(box(8, 10), 1, 1) | at(SQUARE, 9, 4) | at(box(20, 16), 13, 1)),
    "plug": plug(), "gap": gap(),
}

def text(name, board, turns):
    g = board["rows"]; s = board["fixedStarts"]
    return "\n".join(["1", f"{name} {len(g[0])} {len(g)} {len(s)} {turns}", *g, *(f"{x} {y}" for x, y in s), *(f"*{x} {y}" for x, y in board["ways"])]) + "\n"

def play(game, name, board, turns=20000, seconds=60):
    """(name, solved, turns, resets, seconds)"""
    t = time.time()
    try: r = subprocess.run([game], input=text(name, board, turns), text=True, capture_output=True, timeout=seconds)
    except subprocess.TimeoutExpired: return name, False, -1, -1, seconds
    if r.returncode: return name, False, -2, r.returncode, r.stderr[-300:]
    f = r.stdout.split(); return name, f[1] == "1", int(f[2]), int(f[6]), round(time.time() - t, 1)

if __name__ == "__main__":
    free = [a for a in sys.argv[1:] if "=" not in a]; opt = dict(a.split("=") for a in sys.argv[1:] if "=" in a)
    with tempfile.TemporaryDirectory() as tmp:
        game = opt.get("GAME") or f"{tmp}/game"
        if "GAME" not in opt: replay.compile_unit("game", game, "-O2")
        if free:
            kind, style, size, k, a, b = free[0], free[1], *map(int, free[2:6]); boards = {}
            for seed in range(a, b):
                r = random_board(seed, kind, style, size, k)
                if r and opt.get("WANT", "touch" if r[1] else "apart") == ("touch" if r[1] else "apart"): boards[f"{'-'.join(free[:4])}-{seed}{'-crates-touch' * r[1]}{'-goals-touch' * r[2]}"] = r[0]
        else: boards = NAMED
        with concurrent.futures.ThreadPoolExecutor(int(opt.get("JOBS", 4))) as pool:
            done = list(pool.map(lambda n: play(game, n, boards[n], int(opt.get("TURNS", 20000)), int(opt.get("SECONDS", 60))), boards))
    for d in done: print(*d)
    print(f"{' '.join(free) or 'named'}: {sum(d[1] for d in done)} of {len(done)} solved")
    sys.exit(not all(d[1] for d in done))
