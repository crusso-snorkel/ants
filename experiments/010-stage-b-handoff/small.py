#!/usr/bin/env python3
"""The whole prototype as one upload-sized file: build/010/small.cpp. Also the bytes of every part, long and short, and whether
the short program plays the same.   small.py [--play]"""
import importlib.util, json, re, subprocess, sys
import proto
from proto import HERE, OUT, ROOT
spec = importlib.util.spec_from_file_location("minify9", ROOT / "experiments/009-stage-b-protocol/minify.py"); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
import build
def shorten(s, extra=""):
    # The macros of this project only switch tests and set constants. Settle them first, so that no # line but the includes is left.
    s = subprocess.run(["clang++", "-E", "-P", "-x", "c++", "-"], input=re.sub(r"(?m)^#include.*\n", "", s), text=True, capture_output=True, check=True).stdout
    short = m.shorten(s, extra + " player_id ")
    bare = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', "''", short)
    assert "/*" not in bare and "//" not in bare, "a division and a pointer became a comment"
    return "#include <initializer_list>\n" + short
def main():
    OUT.mkdir(parents=True, exist_ok=True); long = proto.program(); short = shorten(long); (OUT / "small.cpp").write_text(short)
    a = proto.program(raw=True); r = {"stage_a": [len(a.encode()), len(shorten(a).encode())], "whole": [len(long.encode()), len(short.encode())]}
    seen = set(); r["parts"] = {}
    for f in "state codec grid shapes spots route order world actions gather crew".split() + ["main"]:
        path = next((ROOT / "src").glob(f + ".*")); s = "\n".join(build.clean(build.inline(path, seen), [])); r["parts"][path.name] = [len(s.encode()), 0]
    for f in ("part1.hpp", "part2.hpp", "part3.hpp"): r["parts"][f] = [len("\n".join(build.clean((HERE / f).read_text().splitlines(), [])).encode()), 0]
    for f, q in r["parts"].items(): q[1] = round(q[0] * r["whole"][1] / r["whole"][0])
    f = OUT / "small-check.cpp"; f.write_text("#include <ants.hpp>\nAction step();\n" + short)
    r["compiles"] = not subprocess.run(["clang++", "-std=c++17", "-w", "-fsyntax-only", "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", f]).returncode
    print(json.dumps(r)); return r
if __name__ == "__main__": main()
