#!/usr/bin/env python3
"""Peak map entries one ant would hold while exploring, with 5x6 chunks: one value for the open
floor bits, plus one 'seen' mask while a tile beside known floor is still unseen in that chunk.
Reuses the exploration model in budget.py. Usage: entries.py solo|meet TASK..."""
import inspect, json, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import budget
peak = {}
def sample(t, known, w):
    if t % 5: return
    for i, k in enumerate(known):
        full, part = set(), set()
        for p, v in enumerate(k):
            if v == 1:
                full.add((p % w // 5, p // w // 6))
                for s in (-w, 1, w, -1):
                    if not k[p + s]: part.add(((p + s) % w // 5, (p + s) // w // 6))
        n = (len(full) + len(part), len(full), len(part))
        peak[i] = max(peak.get(i, n), n)
source = inspect.getsource(budget.explore)
mark = "        want = [None] * n\n"
assert source.count(mark) == 1
space = dict(vars(budget), sample=sample)
exec(source.replace(mark, "        sample(t, known, w)\n" + mark), space)
for task in map(int, sys.argv[2:]):
    peak.clear()
    d = json.loads((budget.KIT / f"environment/tasks/train/{task:03}.json").read_text())
    space["explore"](d, sys.argv[1] == "meet", 1500)
    print(json.dumps({"task": task, "model": sys.argv[1], "peak_entries_open_partial": max(peak.values()),
                      "bytes_at_15_each": 15 * max(peak.values())[0] + 1}))
