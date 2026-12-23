"""Minified bytes of the parts of soko.hpp, by the minifier of tools/build.py. The offline prototype, not yet cut down. Sizes only: this copy is not compiled."""
import pathlib, re, shutil, subprocess, sys, json
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parents[2]; D = ROOT / "scratch/014/size"; sys.dont_write_bytecode = True; sys.path.insert(0, str(ROOT / "tools")); import build
def measure(edit):
    shutil.rmtree(D, ignore_errors=True); shutil.copytree(ROOT / "src", D); s = edit((HERE / "soko.hpp").read_text())
    s = s.replace("#pragma once\nnamespace soko {\n", ""); s = s[:s.rstrip().rindex("}")]; parts = re.split(r"(?m)^// ---- ", s); names = ["start", "memory", "flood", "search", "patches", "groups", "walk"]; assert len(parts) == len(names)
    for n, p in zip(names, parts): (D / f"s_{n}.hpp").write_text("#pragma once\n// " + p)
    m = (D / "main.cpp").read_text(); (D / "main.cpp").write_text(m.replace('#include "packs.hpp"', '#include "packs.hpp"\n' + "\n".join(f'#include "s_{n}.hpp"' for n in names)))
    text, sizes = build.shorten(D); return len(text.encode()) - len(build.shorten(ROOT / "src")[0].encode()), {k: v for k, v in sizes.items() if k.startswith("s_")}
def cut(s):                                              # what the measurements say is not needed: the freeze rule, the counters, a leftover
    s = re.sub(r"  auto stuck = .*?\n    return false; };\n", "", s, flags=re.S).replace(" && !(freezeRule && !reveal && stuck())", ""); s = re.sub(r"  auto lookNew = .*\n", "", s)
    s = re.sub(r"  st\.expanded \+= .*\n", "", s); s = re.sub(r"struct Stats .*\n", "", s); s = s.replace("st.denied++; ", "").replace("if (r) st.inScratch++; ", "").replace("if (arenaSize > st.grown) st.grown = arenaSize; ", "").replace("  st.groups = 0; if (!makeGroups()) return false; st.groups = groupCount; solvedBy = groupCount;", "  if (!makeGroups()) return false;").replace("solvedBy = 1; ", "").replace(", freezeRule = true", "")
    return s
for name, f in (("as it is", lambda s: s), ("without freeze rule and counters", cut)): print(name, *measure(f))
