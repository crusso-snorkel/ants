import subprocess, json
from boards import *
from sokoban import grid
exe = ROOT / "scratch/014/probe"
subprocess.run(["clang++", "-std=c++17", "-O2", "-w", "-I", ROOT / "tests/unit", "-I", ROOT / "src", "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "probe.cpp", "-o", exe], check=True)
text = ""
for t in SOKOBAN:
    b = engine(t, "sokoban"); wall, loads = grid(b); g = [[2 if v else 1 for v in r] for r in wall]
    for _, c, q in loads:
        for x, y in c: g[y][x] |= 4
        for x, y in q: g[y][x] |= 8
    text += f"{t} {len(g[0])} {len(g)}\n" + "\n".join("".join(chr(97 + v) for v in r) for r in g) + "\n%d %d\n" % tuple(b["fixedStarts"][0])
r = subprocess.run([exe], input=text, text=True, capture_output=True, timeout=400); print(r.stdout, r.stderr)
open("today.jsonl", "w").write(r.stdout)
