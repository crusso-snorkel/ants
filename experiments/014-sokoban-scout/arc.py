"""ARC development tasks: writes arc.jsonl (one line a task) and prints the summary. Uses the public files."""
import json, collections, math, zlib, statistics as st
from boards import *
out = []
for fam in ("arc1", "arc2"):
    for t in SPLITS[fam]["development"]:
        b = public(t, fam); tests = [b] + b.get("extraTests", []); pairs = [tuple(p) for p in b["train"]]
        dims = lambda g: (len(g[0]), len(g))
        ins = [dims(i) for i, _ in pairs] + [dims(q["input"]) for q in tests]; outs = [dims(o) for _, o in pairs] + [(q["width"], q["height"]) for q in tests]
        right = 2 + max(i[0] for i in ins); W = right + max(o[0] for o in outs); H = sum(max(i[1], o[1]) + 2 for i, o in zip(ins, outs)) - 2
        shown = [i for i, _ in pairs] + [o for _, o in pairs] + [q["input"] for q in tests]; cells = sum(len(g) * len(g[0]) for g in shown); answer = sum(q["width"] * q["height"] for q in tests)
        colours = {int(v) for g in shown for r in g for v in r}
        entropy = sum(sum(-n * math.log2(n / (len(g) * len(g[0]))) for n in collections.Counter(str(v) for r in g for v in r).values()) for g in shown) / 8
        packed = len(zlib.compress("".join("".join(map(str, r)) for g in shown for r in g).encode(), 9))
        largest = max(len(g) * len(g[0]) for g in shown)
        x = [s[0] for s in b["fixedStarts"]]; y = [s[1] for s in b["fixedStarts"]]
        out.append({"task": t, "family": fam, "ants": len(b["fixedStarts"]), "train": len(pairs), "tests": len(tests), "w": W * 4, "h": H * 4, "cells": cells, "answer": answer, "largest": largest, "raw_bytes": cells * 10 // 24, "entropy_bytes": round(entropy), "zlib_bytes": packed,
                    "one_pair_bytes": max(len(i) * len(i[0]) + len(o) * len(o[0]) for i, o in pairs) * 10 // 24, "colours": len(colours), "same_size": all(i == o for i, o in zip(ins, outs)), "same_output_size": len(set(outs)) == 1,
                    "spread": max(max(x) - min(x), max(y) - min(y))})
with open("arc.jsonl", "w") as f: f.writelines(json.dumps(r) + "\n" for r in out)
for fam in ("arc1", "arc2"):
    r = [q for q in out if q["family"] == fam]; print(fam, len(r), "tasks; ants", collections.Counter(q["ants"] for q in r), "; more than one test:", sum(q["tests"] > 1 for q in r), "; same size in and out:", sum(q["same_size"] for q in r))
    for k in ("train", "tests", "w", "h", "cells", "answer", "raw_bytes", "entropy_bytes", "zlib_bytes", "one_pair_bytes", "colours"):
        v = sorted(q[k] for q in r); print(f"  {k:15} min {v[0]} median {st.median(v)} p90 {v[len(v) * 9 // 10]} max {v[-1]}")
    for lim in (900, 1800, 3600): print("  zlib <=", lim, sum(q["zlib_bytes"] <= lim for q in r), " raw <=", lim, sum(q["raw_bytes"] <= lim for q in r))
    # turns for one ant to see everything (rows of 5 tiles) and four ants to paint the answers: 16 paints and about 16 steps a cell
    print("  board over 1023 tiles either way:", sum(max(q["w"], q["h"]) > 1023 for q in r), "; paint + walk turns with 4 ants, max:", max(q["answer"] for q in r) * 32 // 4)
