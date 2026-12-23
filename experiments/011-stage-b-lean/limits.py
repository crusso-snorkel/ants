#!/usr/bin/env python3
"""limits.py: Piano development boards with their real walls and starts, and ARC development boards with the farthest starts on an open floor; see limits.cpp"""
import concurrent.futures, json, subprocess
import run, minify
from minify import OUT, CPP, ROOT, HERE
F = json.loads((ROOT / "experiments/splits.json").read_text())["families"]
load = lambda t: json.loads((ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{t:03}.json").read_text())
(OUT / "limits.hpp").write_text(minify.plain(HERE / "solver", ["TEST_ROAM"]))
subprocess.run(["clang++", "-std=c++17", "-w", "-O2", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", f'-DPROGRAM="{OUT}/limits.hpp"', "-I", CPP, "-I", ROOT / "tests/unit", HERE / "limits.cpp", "-o", OUT / "limits"], check=True)
def go(t, turns):
    b = load(t); s = b["fixedStarts"]
    if "map" in b:
        g = [["#" if c not in " ." else "." for c in r] for r in b["map"]]
        for q in b["blocks"]:
            for x, y in q["tiles"]: g[y][x] = "B"
    else:
        w, h = max(x for x, _ in s) + 12, max(y for _, y in s) + 12; g = [["."] * w for _ in range(h)]
        for x, y in s: g[min(h - 1, y + 2)][x] = "I"     # evidence of the family beside every start
    q = f"{len(g[0])} {len(g)} {len(s)} {turns}\n" + "\n".join("".join(r) for r in g) + "\n" + "\n".join(f"{x} {y}" for x, y in s) + "\n"
    r = subprocess.run([OUT / "limits"], input=q, text=True, capture_output=True)
    if r.stderr: print(t, r.stderr[-900:])
    return t, json.loads(r.stdout) if not r.returncode else r.stderr[-600:]
arc = sorted(F["arc1"]["development"] + F["arc2"]["development"], key=lambda t: -max(max(p) for p in load(t)["fixedStarts"]))[:4]
with concurrent.futures.ThreadPoolExecutor(6) as p: rows = list(p.map(lambda j: go(*j), [(t, 3000) for t in F["piano"]["development"]] + [(t, 3000) for t in arc]))
for t, r in rows: print(t, "farthest start", max(max(p) for p in load(t)["fixedStarts"]), r)
(HERE / "results/limits.json").write_text(json.dumps(dict(rows)))
