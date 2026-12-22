#!/usr/bin/env python3
"""Runs model.py's gathering on small made-up caves that force ants to meet in one-tile tunnels."""
import json, random
import model
def board(rows, n, seed):
    w = len(rows[0]); assert all(len(r) == w for r in rows)
    crate = [[x, y] for y, r in enumerate(rows) for x, c in enumerate(r) if c == "$"]
    free = [[x, y] for y, r in enumerate(rows) for x, c in enumerate(r) if c == "."]
    return {"width": w, "height": len(rows), "playerCount": n, "map": [r.replace("$", " ").replace(".", " ") for r in rows],
            "blocks": [{"tiles": crate}], "fixedStarts": random.Random(seed).sample(free, n)}
room = ["..........", "..........", "...$$$$...", "...$$$$...", "...$$$$...", "...$$$$...", "..........", ".........."]
CASES = {
    "one tunnel between rooms": ["#" * 40] + [f"#{r}{'.' * 16 if i == 4 else '#' * 16}{'.' * 12}#" for i, r in enumerate(room)] + ["#" * 40],
    "tunnel with a side pocket": ["#" * 40] + [f"#{r}{'.' * 16 if i == 4 else '#' * 7 + '.' + '#' * 8 if i == 3 else '#' * 16}{'.' * 12}#" for i, r in enumerate(room)] + ["#" * 40],
    "dead-end tunnels": ["#" * 40] + [f"#{r}{'.' * 28 if i in (1, 4, 6) else '#' * 28}#" for i, r in enumerate(room)] + ["#" * 40],
}
for name, rows in CASES.items():
    total = {"runs": 0, "all_gathered": 0, "yields": 0, "inherited": 0, "escalations": 0, "slowest": 0}
    for n in (4, 6, 8):
        for seed in range(30):
            r = model.gather(board(rows, n, seed), 3000)[0]
            total["runs"] += 1
            if r.get("all_gathered") is not None: total["all_gathered"] += 1; total["slowest"] = max(total["slowest"], r["all_gathered"])
            for k in ("yields", "inherited", "escalations"): total[k] += r.get(k, 0)
    print(json.dumps({"case": name, **total}))
