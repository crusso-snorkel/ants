#!/usr/bin/env python3
"""One C++ file from solver/, made as short as it goes by tools/build.py, and the bytes of every module in it.

  minify.py [--source DIR] [-DNAME[=V]]...     writes build/013/small.cpp and prints the sizes
"""
import json, pathlib, re, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parents[1]; OUT = ROOT / "build/013"
sys.path.insert(0, str(ROOT / "tools"))
import build
from build import CPP, shorten
STAGE_A = 35399                                    # the committed solver of mazes 1 to 10, with the same minifier
def plain(source, defines=()): return build.build(defines, source)

if __name__ == "__main__":
    a = sys.argv[1:]; source = a[a.index("--source") + 1] if "--source" in a else HERE / "solver"; d = [x[2:] for x in a if x.startswith("-D")]
    OUT.mkdir(parents=True, exist_ok=True); long = plain(source, d); short, sizes = shorten(source, d); (OUT / "small.cpp").write_text(short)
    f = OUT / "small-check.cpp"; f.write_text("#include <ants.hpp>\nAction step();\n" + short)
    ok = not subprocess.run(["clang++", "-std=c++17", "-w", "-O2", "-c", "-I", CPP, f, "-o", OUT / "small-check.o"]).returncode
    ok = ok and not re.findall(r"__Z(?!NK?St|St|[Nn][wa]|d[la])\w+", subprocess.run(["nm", "-u", OUT / "small-check.o"], text=True, capture_output=True, check=True).stdout)  # nothing of its own is missing
    print(json.dumps({"readable": len(long.encode()), "minified": len(short.encode()), "left": 100000 - len(short.encode()), "compiles": ok, "stage_b": len(short.encode()) - STAGE_A, "modules": sizes}))
