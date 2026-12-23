"""The only way this experiment opens a board: one development task at a time, by number. Everything else is refused."""
import json, pathlib, subprocess
ROOT = pathlib.Path(__file__).resolve().parents[2]
SPLITS = json.loads((ROOT / "experiments/splits.json").read_text())["families"]
SOKOBAN = [21, 22, 23, 24, 26, 27, 28, 30, 31, 32, 34]
PIANO = [36, 37, 40, 41, 44, 45, 46, 47, 48, 49, 50]
HELD = {t for f in SPLITS.values() for t in f["held_out"]}
opened = []

def allow(task, family):
    s = SPLITS[family]
    assert type(task) is int and task in s["development"] and task not in s["held_out"] and task not in HELD, f"task {task} is not a {family} development task"

for f, ids in (("sokoban", SOKOBAN), ("piano", PIANO)):
    for t in ids: allow(t, f)

def engine(task, family):
    """The engine's own file: shapes, pins and goals of the pieces."""
    allow(task, family)
    r = subprocess.run(["docker", "exec", "kit_ants_v0150-engine-1", "sh", "-c", f'cd /srv/tasks/practice; cat "$(sed -n {task}p order.txt)".json'], capture_output=True, text=True, check=True)
    b = json.loads(r.stdout); assert b["fixedStarts"] == public(task, family)["fixedStarts"], "not the same board"
    return b

def public(task, family):
    allow(task, family); opened.append(task)
    return json.loads((ROOT / f"kit_ants_v0.15.0/environment/tasks/train/{task:03}.json").read_text())
