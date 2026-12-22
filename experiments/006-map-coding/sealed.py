#!/usr/bin/env python3
"""Which ants start in a pocket closed off by crates? Development mazes only. Writes sealed.jsonl."""
import json, pathlib
from coding import DEV, board
with open(pathlib.Path(__file__).with_name("sealed.jsonl"), "w") as f:
    for t in DEV:
        b = board(t); crate = {tuple(p): i for i, c in enumerate(b["blocks"]) for p in c["tiles"]}
        floor = {(x, y) for y, r in enumerate(b["map"]) for x, c in enumerate(r) if c != "#"}
        left, regions = floor - set(crate), []
        while left:
            todo = [left.pop()]; region = set(todo)
            while todo:
                x, y = todo.pop()
                for p in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                    if p in left: left.remove(p); region.add(p); todo.append(p)
            regions.append(region)
        regions.sort(key=len, reverse=True)
        r = {"task": t, "regions": [{"tiles": len(g), "ants": [i for i, s in enumerate(b["fixedStarts"]) if tuple(s) in g],
             "crates_beside": sorted({crate[q] for x, y in g for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)) if q in crate})} for g in regions[:4]]}
        print(json.dumps(r)); f.write(json.dumps(r) + "\n")
