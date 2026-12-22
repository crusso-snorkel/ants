#!/usr/bin/env python3
"""Settles the reviewers' disagreement about design v1's map format on maze 1, and compares the new one.

v1: 5x6 chunks, one value for floor bits and one 'seen' mask while a tile beside known floor is unseen.
v2: dense box around the floor plus one tile, 18 base-3 digits per value.
Samples every ant on every turn of the exploration model in 002-maze-budget/budget.py, over all 30 ways
the v1 chunk grid can fall. Sizes are of real JSON text. Metadata: 14 (v1's 210 bytes) or 20 ten-digit values.
"""
import inspect, json, multiprocessing, pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "experiments/002-maze-budget"))
import budget
LETTERS = [chr(c) for c in range(35, 127) if c != 92]
size = lambda m: len(json.dumps(m, separators=(",", ":")))

def v1(k, w, a, b, meta):
    full, part = {}, set()
    for p, v in enumerate(k):
        if v == 1:
            x, y = p % w + a, p // w + b
            full[x // 5, y // 6] = full.get((x // 5, y // 6), 0) | 1 << (y % 6 * 5 + x % 5)
            for s in (-w, 1, w, -1):
                if not k[p + s]: part.add((((p + s) % w + a) // 5, ((p + s) // w + b) // 6))
    seen = {c: sum(1 << (y % 6 * 5 + x % 5) for y in range(c[1] * 6, c[1] * 6 + 6) for x in range(c[0] * 5, c[0] * 5 + 5)
                   if 0 <= x - a < w and 0 <= y - b < len(k) // w and k[(y - b) * w + x - a]) for c in part}
    values = list(full.values()) + list(seen.values())
    m = {LETTERS[i % 90] + LETTERS[i // 90]: v for i, v in enumerate(values)}     # two-letter keys
    return len(values), size(m), size(m) + 15 * meta, len(full), len(part)        # one-letter metadata keys

def v2(k, w, meta):
    floor = [p for p, v in enumerate(k) if v == 1]
    x0, x1 = min(p % w for p in floor) - 1, max(p % w for p in floor) + 1
    y0, y1 = min(floor) // w - 1, max(floor) // w + 1
    digits = [k[y * w + x] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
    m = {LETTERS[i // 18]: sum(d * 3 ** j for j, d in enumerate(digits[i:i + 18])) for i in range(0, len(digits), 18)}
    return len(m), size(m), size(m) + 15 * meta

def job(model):
    d = json.loads((budget.KIT / "environment/tasks/train/001.json").read_text())
    snaps, w = set(), d["width"]
    space = dict(vars(budget), sample=lambda t, known, w: snaps.update(map(bytes, known)))
    source = inspect.getsource(budget.explore)
    mark = "        want = [None] * n\n"
    assert source.count(mark) == 1
    exec(source.replace(mark, "        sample(t, known, w)\n" + mark), space)
    space["explore"](d, model == "meet", 400)
    old = max((v1(k, w, a, b, 14) for k in snaps for a in range(5) for b in range(6)), key=lambda r: r[2])
    fixed = max((v1(k, w, 0, 0, 14) for k in snaps), key=lambda r: r[2])
    new = max((v2(k, w, 20) for k in snaps), key=lambda r: r[2])
    return {"model": model, "maps_sampled": len(snaps),
            "v1_board_aligned": dict(zip(("entries", "map_bytes", "with_14_metadata", "floor_chunks", "seen_masks"), fixed)),
            "v1_worst_alignment": dict(zip(("entries", "map_bytes", "with_14_metadata", "floor_chunks", "seen_masks"), old)),
            "v2": dict(zip(("entries", "map_bytes", "with_20_metadata"), new))}

if __name__ == "__main__":
    with multiprocessing.Pool(2) as pool:
        for r in pool.imap(job, ("solo", "meet")): print(json.dumps(r))
