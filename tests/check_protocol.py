#!/usr/bin/env python3
"""Checks the maze protocol probes against the real engine and board.

  check_protocol.py map    map packing, frame sync and merging on single-crate development boards,
                           plus a control without the stationary turn, which must go wrong
  check_protocol.py push   paint-checked pushes, abort relay and joint reset on a synthetic open room

`map` uses the kit engine on port 8080. `push` starts its own copy of the engine image on port 8081
with a synthetic task folder, and removes it afterwards.
"""
import json, pathlib, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "tools"))
from run_tasks import request, wait_healthy
size = lambda m: len(json.dumps(m, separators=(",", ":"), ensure_ascii=False).encode())
KEYS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstu"

def play(engine, name, task, turns, define=""):
    source = define + (HERE / f"probes/{name}.cpp").read_text()
    return request(engine, "simulate", {"language": "cpp", "source": source, "task": task, "maxTurns": turns, "replay": True})

def check_map(task, turns=1200, define=""):
    board = json.loads((HERE.parent / f"kit_ants_v0.15.0/environment/tasks/train/{task:03}.json").read_text())
    run = play("http://localhost:8080", "map_pack", task, turns, define)
    frames, starts = run["frames"], run["frames"][0]["players"]
    floor = {(x, y) for y, r in enumerate(board["map"]) for x, c in enumerate(r) if c != "#"}
    crate = {tuple(p) for b in board["blocks"] for p in b["tiles"]}
    wrong_pos = wrong_tile = peak = tiles = 0
    one_frame = complete = None
    for t, (before, after) in enumerate(zip(frames, frames[1:]), 1):
        full = 0
        for i, m in enumerate(after["memory"]):
            peak = max(peak, size(m))
            p, b = m["0"], m["2"]
            home = starts[p >> 19 & 63]                 # a frame's origin is its owner's start
            at = lambda x, y: (x - 80 + home[0], y - 80 + home[1])
            wrong_pos += at(p & 255, p >> 8 & 255) != tuple(before["players"][i])
            if t % 10 and t != len(frames) - 1: continue
            x0, y0, w, h = b & 255, b >> 8 & 255, b >> 16 & 127, b >> 23 & 127
            known = set()
            for n in range(w * h):
                v = m[KEYS[n // 18]] // 3 ** (n % 18) % 3
                q = at(x0 + n % w, y0 + n // w)
                if v: tiles += 1; wrong_tile += (v == 1) != (q in floor)
                if v == 1: known.add(q)
            full += known >= floor - crate
        if one_frame is None and len({m["0"] >> 19 & 63 for m in after["memory"]}) == 1: one_frame = t
        if complete is None and full == len(starts): complete = t
    assert_bad = sum(m["4"] >> 15 for m in frames[-1]["memory"])
    c = frames[-1]["memory"][0]["3"]
    print(json.dumps({"probe": "map_pack", "define": define.strip(), "task": task, "end": run["reason"], "ants": len(starts),
        "positions_wrong": wrong_pos, "positions_checked": len(starts) * (len(frames) - 1),
        "map_tiles_wrong": wrong_tile, "map_tiles_checked": tiles, "frame_conflicts": assert_bad,
        "one_frame_by": one_frame, "all_maps_complete_by": complete, "peak_json_bytes": peak,
        "crate_box_ok": [(c >> 14 & 127) - (c & 127) + 1, (c >> 21 & 127) - (c >> 7 & 127) + 1]}))
    return wrong_pos + wrong_tile + assert_bad == 0 and run["reason"] == "Turn limit" and peak <= 1024

def check_push():
    w, h = 60, 40
    rows = ["#" * w] + ["#" + " " * (w - 2) + "#"] * (h - 2) + ["#" * w]
    starts = [[14, 18], [14, 19], [14, 20], [8, 21], [26, 19], [34, 20]]
    task = {"id": "open", "family": "maze", "map": rows, "mapScale": 1, "antCount": 6, "fixedStarts": starts,
            "mazeLoads": [{"shape": ["####"] * 4, "start": [15, 18], "target": [39, 18]}]}
    with tempfile.TemporaryDirectory(dir=HERE.parent / "scratch") as tmp:
        folder = pathlib.Path(tmp) / "practice"; folder.mkdir()
        (folder / "open.json").write_text(json.dumps(task)); (folder / "order.txt").write_text("open\n")
        pathlib.Path(tmp).chmod(0o755)
        box = subprocess.run(["docker", "run", "-d", "--rm", "-p", "127.0.0.1:8081:8080", "-e", "TASKS=/probe",
                              "-v", f"{tmp}:/probe:ro", "kit_ants_v0150-engine"], capture_output=True, text=True, check=True).stdout.strip()
        try:
            assert wait_healthy("http://localhost:8081", 60), "probe engine did not start"
            run = play("http://localhost:8081", "push_check", 1, 2000)
        finally:
            subprocess.run(["docker", "stop", box], capture_output=True)
    frames = run["frames"]
    wrong = checked = 0
    for before, after in zip(frames, frames[1:]):
        for i, m in enumerate(after["memory"]):
            checked += 1
            wrong += [m.get("x", 0), m.get("y", 0)] != [before["players"][i][k] - starts[i][k] for k in (0, 1)]
    last = frames[-1]["memory"]
    print(json.dumps({"probe": "push_check", "end": run["reason"], "turns": run["ticks"], "positions_checked": checked,
        "positions_wrong": wrong, "pushes_per_pusher": [m["n"] for m in last[:4]], "failed_pushes_noticed": [m.get("fail", 0) for m in last[:4]],
        "abort_known_at": [m.get("at") for m in last[:4]], "vetoed_resets_noticed": [m.get("veto", 0) for m in last],
        "resets_noticed": [m.get("e", 0) for m in last]}))
    return wrong == 0 and run["passed"]

ok = all([check_map(1), check_map(21), not check_map(1, 300, "#define NO_SYNC\n")]) if sys.argv[1] == "map" else check_push()
sys.exit(0 if ok else 1)
