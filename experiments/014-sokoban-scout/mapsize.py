import json, subprocess
from boards import *
src = ROOT / "scratch/014/src-map"; src.mkdir(parents=True, exist_ok=True)
for f in (ROOT / "src").glob("*.hpp"): (src / f.name).write_text(f.read_text())
(src / "main.cpp").write_text((ROOT / "src/main.cpp").read_text()); s = (src / "state.hpp").read_text(); a = "constexpr int MAP_BYTES = (CAPACITY - exploringBits()) / 8;"; assert a in s; (src / "state.hpp").write_text(s.replace(a, "constexpr int MAP_BYTES = 9000;"))
exe = ROOT / "scratch/014/mapsize"; subprocess.run(["clang++", "-std=c++17", "-O2", "-w", "-I", ROOT / "tests/unit", "-I", src, "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "mapsize.cpp", "-o", exe], check=True)
text = ""
for f, ids in (("sokoban", SOKOBAN), ("piano", PIANO)):
    for t in ids:
        b = public(t, f); g = [[2 if c == "#" else 1 for c in r] for r in b["map"]]
        for q in b["blocks"]:
            for x, y in q["tiles"]: g[y][x] |= 4
        for x, y in b["targets"]: g[y][x] |= 8
        text += f"{t} {len(g[0])} {len(g)}\n" + "\n".join("".join(chr(97 + v) for v in r) for r in g) + "\n"
r = subprocess.run([exe], input=text, text=True, capture_output=True, check=True, timeout=50); print(r.stdout.replace("\n", " ")); open("mapsize.jsonl", "w").write(r.stdout)
