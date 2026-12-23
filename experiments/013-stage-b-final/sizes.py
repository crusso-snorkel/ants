#!/usr/bin/env python3
"""sizes.py [MOST]: minified bytes of every function or table of the modules that stage B adds, the largest first (names that the minifier shares between them make this approximate)"""
import re, sys
import minify
from minify import HERE, build
text = "".join(f"struct Module_{n};\n" + "\n".join(build.clean([l for l in ls if not l.startswith("#include")], [])) + "\n" for n, ls in build.modules(HERE / "solver"))
text = __import__("subprocess").run(["clang++", "-E", "-P", "-x", "c++", "-"], input=text, text=True, capture_output=True, check=True).stdout
module, rows = "", []
for c in build.chunks([t for t in build.TOKEN.findall(text) if not t.isspace()]):
    if c[1].startswith("Module_"): module = c[1][7:]; continue
    names = {}; q = build.joined([t if t in build.FIXED | build.API or not build.WORD.match(t) else names.setdefault(t, "x" if len(names) < 40 else "xx") for t in c if t != "inline"])
    head = " ".join(c[:c.index("(")] if "(" in c else c[:6]); rows.append((len(q), module, head[-60:]))
for r in sorted(rows, reverse=True)[:int(sys.argv[1]) if len(sys.argv) > 1 else 60]: print(*r)
