#!/usr/bin/env python3
"""How many bits does one ant need for a whole maze map? Development mazes only.

Every tile (unknown, floor, wall) is coded in reading order inside the known box. Its probability comes from counts kept per context
of tiles already decoded, so nothing about any maze is built in. "bits" is the ideal arithmetic-coding length. "trained" starts the
counts from the other development mazes' maps, never the maze being measured. Partial maps come from one ant exploring alone, nearest unknown first.
"""
import collections, json, math, multiprocessing, pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
DEV = json.loads((ROOT / "experiments/splits.json").read_text())["families"]["maze"]["development"]
BASE3 = 32 / math.log2(3)

def board(task):
    assert task in DEV
    return json.loads((ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{task:03}.json").read_text())

def snapshots(task, every=40):
    """Known maps along a lone walk, passing through crates. Crates and goals are left out here; codec.cpp and team.cpp include them."""
    rows = board(task)["map"]; H, W = len(rows), max(map(len, rows))
    wall = [[not (x < len(rows[y])) or rows[y][x] == "#" for x in range(W)] for y in range(H)]
    g = [[0] * W for _ in range(H)]
    starts = board(task).get("fixedStarts") or board(task).get("starts")
    at = tuple(starts[0]) if starts else next((x, y) for y in range(H) for x in range(W) if not wall[y][x])
    out, turn = [], 0
    def look():
        for v in range(-2, 3):
            for u in range(-2, 3):
                x, y = at[0] + u, at[1] + v
                if 0 <= x < W and 0 <= y < H: g[y][x] = 2 if wall[y][x] else 1
    look()
    while True:
        prev, q, hit = {at: None}, collections.deque([at]), None
        while q and hit is None:
            x, y = q.popleft()
            for a, b in ((x, y - 1), (x + 1, y), (x, y + 1), (x - 1, y)):
                if not (0 <= a < W and 0 <= b < H): continue
                if g[b][a] == 0: hit = (x, y); break
                if g[b][a] == 1 and (a, b) not in prev: prev[a, b] = (x, y); q.append((a, b))
        if hit is None: break
        path = []
        while hit != at: path.append(hit); hit = prev[hit]
        for p in reversed(path):
            at = p; look(); turn += 1
            if turn % every == 0: out.append((turn, [r[:] for r in g]))
    return out + [(turn, g)]

def runs(g, x, y, W, H, cap):
    get = lambda a, b: g[b][a] if 0 <= a < W and 0 <= b < H else 3
    w, n = get(x - 1, y), get(x, y - 1)
    r = 1
    while r < cap and get(x - 1 - r, y) == w: r += 1
    d = 1
    while d < cap and get(x, y - 1 - d) == n: d += 1
    return get, w, n, r, d

def contexts(g, x, y, W, H):
    get, w, n, r, d = runs(g, x, y, W, H, 8)
    nw, ne = get(x - 1, y - 1), get(x + 1, y - 1)
    small = (w, n, nw, ne)
    return small, small + (get(x + 2, y - 1), get(x, y - 2), get(x - 2, y)), small + (r, d)

def crop(g):
    ys = [y for y, r in enumerate(g) if any(r)]; xs = [x for r in g for x, v in enumerate(r) if v]
    return [r[min(xs):max(xs) + 1] for r in g[min(ys):max(ys) + 1]]

def bits(g, prior=None, learn=False):
    """Adaptive mix of the three contexts, weighted by how well each has predicted so far in its own state."""
    g = crop(g); H, W = len(g), len(g[0])
    count = collections.defaultdict(lambda: [0.05] * 3)
    if prior: count.update({k: v[:] for k, v in prior.items()})
    weight, total = [1 / 3] * 3, 0.0
    for y in range(H):
        for x in range(W):
            v, ps, cs = g[y][x], [], []
            for i, c in enumerate(contexts(g, x, y, W, H)):
                n = count[i, c]; cs.append(n); ps.append([k / sum(n) for k in n])
            p = sum(a * q[v] for a, q in zip(weight, ps))
            total -= math.log2(p)
            weight = [max(a * q[v] / p, 0.02) for a, q in zip(weight, ps)]; s = sum(weight); weight = [a / s for a in weight]
            for n in cs:
                n[v] += 1
                if sum(n) > 255 and not learn: n[:] = [k / 2 for k in n]
    return (total, dict(count)) if learn else total

def one(task):
    snaps = snapshots(task)
    pick = snaps[:: max(1, len(snaps) // 24)] + [snaps[-1]]
    prior = collections.defaultdict(lambda: [0.05] * 3)
    for other in DEV:
        if other == task: continue
        s = snapshots(other, 400)
        for _, g in s[:: max(1, len(s) // 3)] + [s[-1]]:
            for k, v in bits(g, None, True)[1].items():
                scale = 1 / 40
                prior[k] = [a + max(0, b - .05) * scale for a, b in zip(prior[k], v)]
    plain = [bits(g) for _, g in pick]; trained = [bits(g, prior) for _, g in pick]
    full = crop(snaps[-1][1]); tiles = len(full) * len(full[0])
    return {"task": task, "box": [len(full[0]), len(full)], "tiles": tiles, "solo_turns": snaps[-1][0], "base3_bits": round(tiles / 18 * 31),
            "full_bits": round(plain[-1]), "peak_bits": round(max(plain)), "full_bits_trained": round(trained[-1]), "peak_bits_trained": round(max(trained)),
            "contexts": len(prior)}

if __name__ == "__main__":
    with multiprocessing.Pool(7) as pool, open(pathlib.Path(__file__).with_name("coding.jsonl"), "w") as f:
        for r in pool.imap(one, DEV, 1): print(json.dumps(r), flush=True); f.write(json.dumps(r) + "\n")
