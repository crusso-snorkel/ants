import json, subprocess, sys, shutil
from boards import *
from sokoban import grid
src = ROOT / "scratch/014/src-{}".format(sys.argv[2] if len(sys.argv) > 2 else "to"); shutil.rmtree(src, ignore_errors=True); shutil.copytree(ROOT / "src", src)   # a copy with room for longer routes
s = (src / "state.hpp").read_text(); assert "MAX_LEGS = 30" in s; (src / "state.hpp").write_text(s.replace("MAX_LEGS = 30", "MAX_LEGS = 90"))
exe = ROOT / "scratch/014/replay-{}".format(sys.argv[2] if len(sys.argv) > 2 else "to"); subprocess.run(["clang++", "-std=c++17", "-O2", "-w", "-I", ROOT / "tests/unit", "-I", src, "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "replay_plan.cpp", "-o", exe], check=True)
KEY = sys.argv[2] if len(sys.argv) > 2 else "to"   # each_leg: every leg is a journey of its own, so the crew walks round freely
out = []
for l in open(sys.argv[1]):
    r = json.loads(l)
    if not r["solved"]: continue
    b = engine(int(r["task"]), "sokoban"); wall, loads = grid(b); text = f'{r["task"]} {len(wall[0])} {len(wall)} {len(loads)} {len(r[KEY])}\n' + "\n".join("".join("#" if v else "." for v in q) for q in wall) + "\n"
    for s, c, q in loads:
        cells = [(x, y) for y, z in enumerate(s) for x, v in enumerate(z) if v == "#"]; x0 = min(x for x, _ in c); y0 = min(y for _, y in c); text += " ".join(map(str, [len(cells), x0, y0, *[v for p in cells for v in p]])) + "\n"
    text += "%d %d\n" % tuple(b["fixedStarts"][0]) + "\n".join(" ".join(map(str, z)) for z in r[KEY]) + "\n"
    z = subprocess.run([exe], input=text, text=True, capture_output=True, timeout=50); q = json.loads(z.stdout); q["weight"] = r["weight"]; out.append(q); print(q, flush=True)
open(sys.argv[1].replace(".jsonl", f"-walked-{KEY}.jsonl"), "w").writelines(json.dumps(q) + "\n" for q in out)
