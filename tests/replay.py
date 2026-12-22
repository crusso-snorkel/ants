"""Decodes the solver's memory from a replay and checks it against the real board."""
import json, pathlib, re
ROOT = pathlib.Path(__file__).resolve().parent.parent
TASKS = ROOT / "kit_ants_v0.15.0/environment/tasks/train"
SOURCE = (ROOT / "src/state.hpp").read_text()
constant = lambda name: int(re.search(rf"\b{name} = (\d+)", SOURCE)[1])
META = re.search(r'META\[\] = "(.+)"', SOURCE)[1]
PHASES = re.search(r"enum Phase \{ (.+) \}", SOURCE)[1].split(", ")
WHY = re.search(r"enum Why \{ (.+) \}", SOURCE)[1].split(", ")

def _fields():
    body = re.search(r"void fields\(IO &io, State &s\) \{(.+?)\n\}", SOURCE, re.S)[1]
    out, group, n = [], None, 1
    for line in body.splitlines():
        if m := re.search(r"for \(int i = 0; i < (\w+)", line):
            n, group = int(m[1]) if m[1].isdigit() else constant(m[1]), []
        if m := re.search(r"io\(s\.([\w.]+)(\[i\])?, (\w+)\)", line):
            bits = int(m[3]) if m[3].isdigit() else constant(m[3])
            if m[2]: group.append((m[1], bits))
            else: out.append((m[1], bits))
        if group and (line.startswith("  }") or line.startswith("  for") and "io(" in line):
            out += [(f"{name}{i}", bits) for i in range(n) for name, bits in group]; group = None
    return out
FIELDS = _fields()
size = lambda memory: len(json.dumps(memory, separators=(",", ":"), ensure_ascii=False).encode())

def decode(memory):
    word = at = 0
    for i, key in enumerate(META): word |= (memory.get(key, 0) & 0x7FFFFFFF) << (31 * i)
    out = {}
    for name, bits in FIELDS: out[name] = word >> at & ((1 << bits) - 1); at += bits
    return out

def check(run, board=None):
    """Returns the numbers worth reporting. board: a kit task file's contents, for map checks."""
    frames = run["frames"]
    starts = frames[0]["players"]
    floor = {(x, y) for y, r in enumerate(board["map"]) for x, c in enumerate(r) if c != "#"} if board and "map" in board else None
    keys = re.search(r'MAP_KEYS\[\] = "(.+)"', (ROOT / "src/grid.hpp").read_text())[1]
    r = {"positions_wrong": 0, "positions_checked": 0, "map_tiles_wrong": 0, "peak_bytes": 0, "paint_turns": 0, "phases": {}, "why": {}, "first_wrong": None}
    seen = {}
    for n, (before, after) in enumerate(zip(frames, frames[1:]), 1):
        t = after.get("turn", n)            # the engine thins out long replays
        single = t - before.get("turn", n - 1) == 1
        r["paint_turns"] += len(after["paint"])
        for i, m in enumerate(after["memory"]):
            if seen.get(i) == (m, after["players"][i]): continue        # a halted ant
            seen[i] = (m, after["players"][i])
            s = decode(m)
            r["peak_bytes"] = max(r["peak_bytes"], size(m))
            phase = PHASES[s["phase"]] + ("+abort" if s["abort"] else "")
            r["phases"].setdefault(phase, [t, 0])[1] = t
            if s["why"]: r["why"].setdefault(WHY[s["why"]], t)
            if phase == "HALT": continue
            ox, oy = starts[s["frame"]]
            r["positions_checked"] += single
            if single and [s["x"] - 80 + ox, s["y"] - 80 + oy] != before["players"][i]:
                r["positions_wrong"] += 1; r["first_wrong"] = r["first_wrong"] or [t, i]
            if floor and t % 50 == 0:
                w, h = s["box.w"], s["box.h"]
                for n in range(w * h):
                    v = m[keys[n // 18]] // 3 ** (n % 18) % 3
                    q = (s["box.x"] + n % w - 80 + ox, s["box.y"] + n // w - 80 + oy)
                    r["map_tiles_wrong"] += bool(v) and (v == 1) != (q in floor)
    r["resets"] = max(decode(m)["epoch"] for m in frames[-1]["memory"])
    return r
