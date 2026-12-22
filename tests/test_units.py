#!/usr/bin/env python3
"""Compiles tests/unit/units.cpp with sanitizers and runs it, with development maze 3 for the route check."""
import json, pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
KIT = ROOT / "kit_ants_v0.15.0"
TASKS = [1, 3]
splits = json.loads((ROOT / "experiments/splits.json").read_text())["families"]["maze"]["development"]
assert set(TASKS) <= set(splits)
with tempfile.TemporaryDirectory() as tmp:
    tmp = pathlib.Path(tmp); boards = []
    for t in TASKS:
        d = json.loads((KIT / f"environment/tasks/train/{t:03}.json").read_text())
        rows = [list(r) for r in d["map"]]
        for x, y in d["targets"]: rows[y][x] = "."
        for b in d["blocks"]:
            for x, y in b["tiles"]: rows[y][x] = "$"
        boards.append(tmp / f"maze{t}.txt"); boards[-1].write_text("\n".join(map("".join, rows)) + "\n")
    subprocess.run(["clang++", "-std=c++17", "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-Wno-unknown-attributes", "-Wno-ignored-attributes", "-I", KIT / "services/engine/engine/cpp", ROOT / "tests/unit/units.cpp", "-o", tmp / "units"], check=True)
    sys.exit(subprocess.run([tmp / "units", *boards]).returncode)
