#!/usr/bin/env python3
"""Assemble src/main.cpp and its headers into build/program.cpp, the single upload file.

  tools/build.py [--out FILE] [--define NAME[=VALUE]]...

Headers are inlined once, in the order they are first included. Comments, blank lines and
indentation are dropped. --define is for the failure tests in tests/check_solver.py; the default
build has none, and TEST_ blocks are left out of it.
"""
import argparse, pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parent.parent
LIMIT = 100_000

def inline(path, done):
    path = path.resolve()
    if path in done: return []
    done.add(path)
    out = []
    for line in path.read_text().splitlines():
        m = re.match(r'\s*#include "(.+)"', line)
        out += inline(path.parent / m[1], done) if m else [line]
    return out

def clean(lines, defines):
    out, keep, inside_test = [], True, False
    for line in lines:
        text = line.strip()
        test = re.match(r"#ifdef (TEST_\w+)", text)
        if test: keep, inside_test = test[1] in defines, True; continue        # TEST_ blocks are never nested
        if inside_test and re.match(r"#endif\b", text): keep, inside_test = True, False; continue
        if not keep or text.startswith("#pragma once"): continue
        # The sources have no "//" inside string literals.
        text = re.sub(r"\s*//.*$", "", text)
        if text: out.append(text)
    return out

def build(defines=()):
    names = [d.partition("=")[0] for d in defines]
    head = [f"#define {n} {v or 1}" for n, _, v in (d.partition("=") for d in defines)]
    return "\n".join(head + clean(inline(ROOT / "src/main.cpp", set()), names)) + "\n"

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--out", type=pathlib.Path, default=ROOT / "build/program.cpp")
    p.add_argument("--define", action="append", default=[])
    a = p.parse_args()
    text = build(a.define)
    size = len(text.encode())
    if size > LIMIT: sys.exit(f"Error: {size} bytes, over the {LIMIT} limit")
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(text)
    print(f"{a.out}: {size} bytes")
