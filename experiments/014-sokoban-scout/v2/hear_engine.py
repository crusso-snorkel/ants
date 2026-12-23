"""The same question as hear.py, from real engine replays of build/program.cpp on the development mazes, own layouts. Writes hear_engine.jsonl."""
import json, pathlib, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parents[2]; sys.dont_write_bytecode = True; sys.path[:0] = [str(ROOT / "tools")]
from run_tasks import request
MAZES = [1, 3, 4, 8, 9, 10, 12, 13, 15, 16, 17, 18, 19, 20]; F = json.loads((ROOT / "experiments/splits.json").read_text())["families"]["maze"]
for t in MAZES: assert t in F["development"] and t not in F["held_out"]
KEYS = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&("; exe = ROOT / "scratch/014/hear_engine"
subprocess.run(["clang++", "-std=c++17", "-O2", "-w", "-I", ROOT / "tests/unit", "-I", ROOT / "src", "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", HERE / "hear_engine.cpp", "-o", exe], check=True)
source = (ROOT / "build/program.cpp").read_text()
def go(t):
    r = request("http://127.0.0.1:" + PORT, "simulate", {"language": "cpp", "source": source, "task": t, "maxTurns": 1500, "replay": True}, silence=300); text = ""
    for i, f in enumerate(r["frames"]):
        for a, m in enumerate(f.get("memory", [])[:4]):
            if m: v = [m.get(k, 0) for k in KEYS]; text += f'{f.get("turn", i)} {a} {len(v)} ' + " ".join(map(str, v)) + "\n"
    first, only, whole = {}, {}, {}; false = 0; now = {}
    for l in subprocess.run([exe], input=text, text=True, capture_output=True, check=True).stdout.splitlines():
        T, a, roster, w, frame = map(int, l.split()); now[a] = (roster, w, frame)
        if roster >> 4: first.setdefault(a, T)
        if roster == 15: only.setdefault(a, T); (w and whole.setdefault(a, T))
        if a == 3: false += all(v[0] == 15 and v[1] for v in now.values())
    return {"task": t, "frames": len(r["frames"]), "turns": r["ticks"], "knows_of_more": first, "exactly_four": only, "exactly_four_and_whole": whole, "false_team_turns": false}
PORT = subprocess.run(["docker", "port", "kit_ants_v0150-engine-1", "8080"], capture_output=True, text=True, check=True).stdout.split("\n")[0].split(":")[-1].strip()
with ThreadPoolExecutor(3) as pool: rows = list(pool.map(go, MAZES))
(HERE / "hear_engine.jsonl").write_text("".join(json.dumps(r) + "\n" for r in rows))
for r in rows: print(r)
