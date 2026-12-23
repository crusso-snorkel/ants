"""The same rounds in the kit's own compiler and WebAssembly, with memory that really grows; and the cost of growth for a call of build/program.cpp. No engine game."""
import pathlib, re, subprocess, sys, json, shutil
from run import *
sys.path.insert(0, str(ROOT / "tools")); import build
D = TMP / "wasm"; D.mkdir(exist_ok=True); boards_ = ";".join(text(t).replace("\n", " ") for t in SOKOBAN)
src = build.build([], ROOT / "src"); assert src.count("Action step() {") == 1
mine = (HERE / "round.cpp").read_text().replace('#include "soko.hpp"', (HERE / "soko.hpp").read_text().replace("#pragma once", ""))
(D / "round.cpp").write_text(src.replace("Action step() {", "Action mazeStep() {") + "\nstatic const char BOARDS[] = " + json.dumps(boards_) + ";\n" + mine)
shutil.copy(ROOT / "build/program.cpp", D / "program.cpp"); shutil.copy(HERE / "wasm.mjs", D / "wasm.mjs")
r = subprocess.run(["docker", "run", "--rm", "--network", "none", "-v", f"{D}:/x:ro", "--entrypoint", "sh", "kit_ants_v0150-engine", "-c", "node engine/cpp/compile.js < /x/round.cpp > /tmp/round.wasm && node engine/cpp/compile.js < /x/program.cpp > /tmp/program.wasm && cp /x/wasm.mjs /tmp/ && node /tmp/wasm.mjs"], capture_output=True, text=True)
print(r.stdout, r.stderr[-1500:]); (HERE / "wasm.txt").write_text(r.stdout)
