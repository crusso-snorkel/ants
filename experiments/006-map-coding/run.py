#!/usr/bin/env python3
"""Compiles codec.cpp and team.cpp and runs both on the development mazes. Writes codec.jsonl and team.jsonl."""
import json, pathlib, subprocess, tempfile
from concurrent.futures import ThreadPoolExecutor
from coding import DEV, board, crop, snapshots
HERE = pathlib.Path(__file__).parent

def tiles(t):
    """The whole board: a = unknown, b = floor, c = wall; crate adds 4 and goal adds 8."""
    b = board(t); rows = b["map"]; w = max(map(len, rows))
    g = [[2 if c == "#" else 1 for c in r.ljust(w, "#")] for r in rows]
    for block in b["blocks"]:
        for x, y in block["tiles"]: g[y][x] |= 4
    for x, y in b["targets"]: g[y][x] |= 8
    return g
text = lambda g: "\n".join("".join(chr(97 + v) for v in r) for r in g)

def maps(t):
    s = snapshots(t); real = tiles(t); out = []
    for _, g in s[::max(1, len(s) // 40)] + [s[-1]]:
        g = crop([[r and v for r, v in zip(a, b)] for a, b in zip(g, real)]); out.append(f"{len(g[0])} {len(g)}\n" + text(g))
    return "\n".join(out) + "\n"

def team(t):
    b = board(t); g = tiles(t)
    return f"{len(g[0])} {len(g)} {len(b['fixedStarts'])}\n" + text(g) + "\n" + "\n".join(f"{x} {y}" for x, y in b["fixedStarts"]) + "\n"

with tempfile.TemporaryDirectory() as tmp:
    for name in ("codec", "team"): subprocess.run(["clang++", "-std=c++17", "-O2", "-Wall", HERE / f"{name}.cpp", "-o", f"{tmp}/{name}"], check=True)
    def go(name, text, *args): return json.loads(subprocess.run([f"{tmp}/{name}", *args], input=text, text=True, capture_output=True, check=True).stdout)
    with ThreadPoolExecutor(6) as pool:
        for name, results in (("codec", pool.map(lambda t: go("codec", maps(t)), DEV)), ("team", pool.map(lambda t: go("team", team(t), "1300", "1000", "700"), DEV))):
            with open(HERE / f"{name}.jsonl", "w") as f:
                for t, r in zip(DEV, results): r = {"task": t, **r}; print(r, flush=True); f.write(json.dumps(r) + "\n")
