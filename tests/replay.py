"""Checks what the ants believed in a replay against the real board, using the solver's own decoder."""
import atexit, json, pathlib, re, shutil, subprocess, tempfile
ROOT = pathlib.Path(__file__).resolve().parent.parent
KIT = ROOT / "kit_ants_v0.15.0"
TASKS = KIT / "environment/tasks/train"
SOURCE = (ROOT / "src/state.hpp").read_text()
KEYS = re.search(r'KEYS\[\] = "(.+)"', SOURCE)[1]
names = lambda enum: re.search(rf"enum {enum} \{{ (.+) \}}", SOURCE)[1].split(", ")
PHASES, WHY = names("Phase"), names("Why")
NAMES = "T id x y phase why epoch abort errors turn whole map_bits planned tiles_wrong marks_wrong unsure".split()
size = lambda memory: len(json.dumps(memory, separators=(",", ":"), ensure_ascii=False).encode())
_tool = None

def compile_unit(name, out, *flags):
    subprocess.run(["clang++", "-std=c++17", "-Wall", "-Wno-unknown-attributes", "-Wno-ignored-attributes", "-Wno-missing-braces", *flags, "-I", KIT / "services/engine/engine/cpp",
                    ROOT / f"tests/unit/{name}.cpp", "-o", out], check=True)

def tool():
    global _tool
    if not _tool:
        folder = tempfile.mkdtemp(); atexit.register(shutil.rmtree, folder)
        _tool = f"{folder}/decode"; compile_unit("decode", _tool, "-O2")
    return _tool

def tiles(board):
    """The board as map codes: 1 floor, 2 wall, +4 crate, +8 goal."""
    rows = board["map"]; w = max(map(len, rows))
    g = [[2 if c == "#" else 1 for c in r.ljust(w, "#")] for r in rows]
    crates = [p for b in board.get("blocks", []) for p in b["tiles"]]; goals = list(board.get("targets", []))
    for load in board.get("mazeLoads", []):
        cells = [(x, y) for y, r in enumerate(load["shape"]) for x, c in enumerate(r) if c == "#"]
        crates += [(load["start"][0] + x, load["start"][1] + y) for x, y in cells]
        goals += [(load["target"][0] + x, load["target"][1] + y) for x, y in cells]
    for x, y in crates: g[y][x] |= 4
    for x, y in goals: g[y][x] |= 8
    return g

def crate_rows(board):
    """The board in the letters of tests/unit/game.cpp, where touching crates stay apart."""
    rows = [[chr(97 + v) for v in r] for r in tiles(board)]
    crates = [b["tiles"] for b in board.get("blocks", [])] + [[(l["start"][0] + x, l["start"][1] + y) for y, r in enumerate(l["shape"]) for x, c in enumerate(r) if c == "#"] for l in board.get("mazeLoads", [])]
    for i, tiles_ in enumerate(crates):
        for x, y in tiles_: rows[y][x] = chr(65 + 2 * i + (ord(rows[y][x]) - 97 >> 3))
    return ["".join(r) for r in rows]

def decode(run, board=None):
    """Yields (turn, whether the frame before is one turn older, ant, memory, beliefs, position before) for each changed memory."""
    frames = run["frames"]; starts = frames[0]["players"]
    g = tiles(board) if board and "map" in board else [[1]]
    text, rows = [f"{len(g[0])} {len(g)} {len(starts)}"] + ["".join(chr(97 + v) for v in r) for r in g] + [f"{x} {y}" for x, y in starts], []
    last = {}
    for n, (before, after) in enumerate(zip(frames, frames[1:]), 1):
        t = after.get("turn", n)                        # the engine thins out long replays
        single = t - before.get("turn", n - 1) == 1
        for i, m in enumerate(after["memory"]):
            if last.get(i) is m or last.get(i) == m: continue       # a halted ant
            last[i] = m
            values = [m.get(k, 0) for k in KEYS]
            while values and not values[-1]: values.pop()
            text.append(f"{i} {len(values)} " + " ".join(map(str, values)))
            rows.append((t, single, i, m, before["players"][i]))
    out = subprocess.run([tool()], input="\n".join(text) + "\n", text=True, capture_output=True, check=True).stdout.splitlines()
    assert len(out) == len(rows), (len(out), len(rows))
    for (t, single, i, m, at), line in zip(rows, out): yield t, single, i, m, dict(zip(NAMES, map(int, line.split()))), at

def check(run, board=None):
    """Returns the numbers worth reporting. board: a kit task file's contents, for map checks."""
    r = {"positions_wrong": 0, "positions_checked": 0, "map_tiles_wrong": 0, "marks_wrong": 0, "planned_marks_wrong": 0, "peak_bytes": 0, "peak_map_bits": 0, "paint_turns": 0,
         "phases": {}, "why": {}, "whole": None, "planned": None, "crates": {}, "first_wrong": None, "resets": 0}
    wrong = {}
    r["paint_turns"] = sum(len(f["paint"]) for f in run["frames"][1:])
    for t, single, i, m, s, at in decode(run, board):
        r["peak_bytes"] = max(r["peak_bytes"], size(m)); r["peak_map_bits"] = max(r["peak_map_bits"], s["map_bits"])
        phase = PHASES[s["phase"]] + ("+abort" if s["abort"] else "")
        r["phases"].setdefault(phase, [t, 0])[1] = t
        if s["why"]: r["why"].setdefault(WHY[s["why"]], t)
        r["resets"] = max(r["resets"], s["epoch"])
        if s["whole"] and r["whole"] is None: r["whole"] = t
        if s["planned"] and r["planned"] is None: r["planned"] = t
        if s["turn"] > 0: r["crates"].setdefault(s["turn"], t)
        if phase == "HALT": continue
        single = single and not s["unsure"]             # for one turn after a reset the place may be the old one
        r["positions_checked"] += single
        if single and [s["x"], s["y"]] != at: r["positions_wrong"] += 1; r["first_wrong"] = r["first_wrong"] or [t, i]
        if board and "map" in board:
            for k in ("tiles", "marks"): wrong[k, i] = max(wrong.get((k, i), 0), s[k + "_wrong"])
            if s["planned"]: r["planned_marks_wrong"] = max(r["planned_marks_wrong"], s["marks_wrong"])
            if s["tiles_wrong"]: r["first_wrong"] = r["first_wrong"] or [t, i]
    r["map_tiles_wrong"] = sum(v for (k, _), v in wrong.items() if k == "tiles")
    r["marks_wrong"] = sum(v for (k, _), v in wrong.items() if k == "marks")
    return r
