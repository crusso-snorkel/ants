#!/usr/bin/env python3
"""Runs the probe programs in tests/probes on the real engine and checks what they show."""
import json, pathlib, sys, urllib.request
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "tools"))
from run_tasks import request
ENGINE = "http://localhost:8080"

def play(name, task, turns, define="", replay=False):
    source = define + (HERE / f"probes/{name}.cpp").read_text()
    data = {"language": "cpp", "source": source, "task": task, "maxTurns": turns}
    if replay:
        data["replay"] = True
    request(ENGINE, "check", {"language": "cpp", "source": source})
    return request(ENGINE, "simulate", data)

for n in (68, 69):
    print(f"capacity: {n} ten-digit values ->", play("capacity", 1, 3, f"#define N {n}\n")["reason"])
for task in (1, 10, 20):
    run = play("dead_reckoning", task, 5000, replay=True)
    frames, start = run["frames"], run["frames"][0]["players"]
    wrong = checked = lost = 0
    for before, after in zip(frames, frames[1:]):
        for i, m in enumerate(after["memory"]):
            checked += 1
            real = [before["players"][i][k] - start[i][k] for k in (0, 1)]
            wrong += real != [m.get("x", 0), m.get("y", 0)]
    lost = sum(m.get("f", 0) for m in frames[-1]["memory"])
    print(f"dead reckoning, task {task}: {run['reason']}, {len(start)} ants, {checked} positions checked, "
          f"{wrong} wrong, {lost} lost contests detected")
for size, turns in (((29, 29), 2000), ((132, 118), 200)):
    run = play("plan_cost", 1, turns, f"#define W {size[0]}\n#define H {size[1]}\n")
    print(f"flood fill of {size[0]}x{size[1]}x4 on every step: {run['elapsedMs'] / turns / 6:.3f} ms per step ({run['reason']})")
