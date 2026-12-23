#!/usr/bin/env python3
"""Plays reshuffled start layouts in the real engine, and compares with the native games: solved or not, and if solved, on which turn.

  engine.py PROGRAM.cpp [--boards FILE] NATIVE.jsonl...        every game in these files, in an engine of its own that is stopped afterwards; prints one line a game.
  --boards: made-up boards, and the native games on them
"""
import json, pathlib, random, subprocess, sys, tempfile
from minify import ROOT
sys.path[:0] = [str(ROOT / "experiments/009-stage-b-protocol"), str(ROOT / "tools")]
import boards
from run_tasks import request, wait_healthy
def raw(t):                                        # the engine's own file of a development board, which has the crates' shapes
    b = boards.board(t)                            # refuses held-out tasks
    r = json.loads(subprocess.run(["docker", "run", "--rm", "--entrypoint", "sh", "kit_ants_v0150-engine", "-c", f'cd /srv/tasks/practice; cat "$(sed -n {int(t)}p order.txt)".json'], capture_output=True, text=True, check=True).stdout)
    assert r["fixedStarts"] == b["fixedStarts"], "not the same board"
    return r
made = {}
if "--boards" in sys.argv:
    i = sys.argv.index("--boards"); made = {b["name"]: json.dumps(b) for b in map(json.loads, open(sys.argv[i + 1]))}; del sys.argv[i:i + 2]
source = pathlib.Path(sys.argv[1]).read_text(); games = [json.loads(l) for f in sys.argv[2:] for l in open(f)]
with tempfile.TemporaryDirectory(dir=ROOT / "scratch") as tmp:
    folder = pathlib.Path(tmp) / "practice"; folder.mkdir(); pathlib.Path(tmp).chmod(0o755)
    file = made or {t: json.dumps(raw(t)) for t in {g["task"] for g in games}}
    for i, g in enumerate(games):
        b = json.loads(file[g["task"]])
        if g["seed"]: random.Random(1000 * g["task"] + g["seed"]).shuffle(b["fixedStarts"])
        (folder / f"m{i}.json").write_text(json.dumps(b))
    (folder / "order.txt").write_text("".join(f"m{i}\n" for i in range(len(games))))
    box = subprocess.run(["docker", "run", "-d", "--rm", "-p", "127.0.0.1::8080", "-e", "TASKS=/probe", "-v", f"{tmp}:/probe:ro", "kit_ants_v0150-engine"], capture_output=True, text=True, check=True).stdout.strip()
    try:
        port = subprocess.run(["docker", "port", box, "8080"], capture_output=True, text=True, check=True).stdout.split(":")[-1].strip()
        engine = f"http://127.0.0.1:{port}"
        assert wait_healthy(engine, 60), "engine did not start"
        for i, g in enumerate(games):
            r = request(engine, "simulate", {"language": "cpp", "source": source, "task": i + 1, "maxTurns": 20000}, silence=300)
            print(json.dumps({"task": g["task"], "seed": g["seed"], "passed": r["passed"], "end": r["reason"], "turns": r["ticks"], "native": g["turns"], "same": r["passed"] == bool(g["solved"]) and (not r["passed"] or r["ticks"] == g["solved"])}), flush=True)   # an unsolved game has no turn count to compare
    finally: subprocess.run(["docker", "stop", box], capture_output=True)
