#!/usr/bin/env python3
"""Storage check for the development mazes and Sokoban boards: how many 5x6 map chunks hold open
floor, and whether any crate tile is out of sight from every tile around the crate."""
import json, pathlib
ROOT = pathlib.Path(__file__).resolve().parents[2]
fam = json.loads((ROOT / "experiments/splits.json").read_text())["families"]
for f in ("maze", "sokoban"):
    for t in fam[f]["development"]:
        d = json.loads((ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{t:03}.json").read_text())
        g = d["map"]; w, h = d["width"], d["height"]
        # Worst case over the 30 ways the chunk grid can fall on the board.
        n = max(len({((x + a) // 5, (y + b) // 6) for y in range(h) for x in range(w) if g[y][x] != "#"})
                for a in range(5) for b in range(6))
        hidden = []
        for c in d["blocks"]:
            s = {tuple(p) for p in c["tiles"]}
            out = {(x + a, y + b) for x, y in s for a in (-1, 0, 1) for b in (-1, 0, 1)} - s
            out = {p for p in out if g[p[1]][p[0]] != "#"}
            hidden.append(sum(all(max(abs(x - a), abs(y - b)) > 2 for a, b in out) for x, y in s))
        print(json.dumps({"task": t, "family": f, "size": [w, h], "ants": d["playerCount"], "chunks": n,
                          "chunks_per_ant": round(n / d["playerCount"], 1),
                          "crate_tiles": [len(c["tiles"]) for c in d["blocks"]], "hidden_tiles": hidden}))
