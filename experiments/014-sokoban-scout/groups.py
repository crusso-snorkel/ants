"""Boards 28 and 34 in two groups of crates: the others stand still, as walls. Which crates belong together is given by hand here. Writes groups.jsonl."""
import json, subprocess
from concurrent.futures import ThreadPoolExecutor
from solve import *
def part(t, movable, done, start, config=(8, 20, 1000000)):    # done: crates already on their own goal
    b = engine(t, "sokoban"); wall, loads = grid(b); wall = [r[:] for r in wall]; kinds = []; crates = ""
    for i, (s, c, q) in enumerate(loads):
        if i not in movable:
            for x, y in (q if i in done else c): wall[y][x] = True
            continue
        if s not in kinds: kinds.append(s)
        cells = [(x, y) for y, r in enumerate(s) for x, v in enumerate(r) if v == "#"]; at = lambda z: (min(x for x, _ in z), min(y for _, y in z))
        crates += " ".join(map(str, [kinds.index(s), len(cells), *at(c), *at(q), *[v for p in cells for v in p]])) + "\n"
    return f"{t}:{''.join(chr(65 + i) for i in movable)} {len(wall[0])} {len(wall)} {len(movable)} %d %d %d\n" % config + "\n".join("".join("#" if v else "." for v in r) for r in wall) + "\n" + crates + "%d %d\n" % start
jobs = [part(28, [0, 1], [], (18, 11)), part(28, [2, 3], [0, 1], (18, 11)), part(34, [0, 1, 2], [], (17, 2)), part(34, [3, 4, 5], [0, 1, 2], (17, 2))]
def go(x):
    try: return subprocess.run([exe], input=x, text=True, capture_output=True, timeout=50).stdout
    except subprocess.TimeoutExpired: return json.dumps({"task": x.split()[0], "solved": False, "note": "50 seconds"}) + "\n"
with ThreadPoolExecutor(4) as pool: lines = list(pool.map(go, jobs))
open("groups.jsonl", "w").writelines(lines)
for l in lines: r = json.loads(l); print({k: v for k, v in r.items() if k not in ("to", "order", "each_leg")})
