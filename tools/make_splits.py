#!/usr/bin/env python3
"""Write experiments/splits.json once: a seeded 70/30 split of the practice tasks by family.

Task numbers and families come from the kit's task list only; board contents are not used.
Refuses to overwrite, because the split must not change after development starts.
"""
import json
import pathlib
import random
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
TASKS = ROOT / "kit_ants_v0.15.0/environment/tasks/train"
OUT = ROOT / "experiments/splits.json"
SEED = 20261222
HELD_OUT_FRACTION = 0.30
# Practice maze 1 is the named design target, so it cannot serve as held-out data.
PINNED_DEV = [1]
FAMILIES = {"Group A": "maze", "Group B": "sokoban", "Group C": "piano",
            "Group D": "arc1", "Group E": "arc2"}


def main():
    if OUT.exists():
        sys.exit(f"{OUT} already exists; the split is written once")
    by_family = {name: [] for name in FAMILIES.values()}
    for path in TASKS.glob("*.json"):
        task = json.loads(path.read_text())
        by_family[FAMILIES[task["kind"]]].append(task["task"])
    rng = random.Random(SEED)
    families = {}
    for name, tasks in by_family.items():
        tasks.sort()
        pool = [t for t in tasks if t not in PINNED_DEV]
        rng.shuffle(pool)
        held = sorted(pool[:round(len(tasks) * HELD_OUT_FRACTION)])
        families[name] = {"development": [t for t in tasks if t not in held], "held_out": held}
    data = {
        "seed": SEED,
        "held_out_fraction": HELD_OUT_FRACTION,
        "pinned_development": PINNED_DEV,
        "method": "tools/make_splits.py: random.Random(seed), families in catalog order, "
                  "shuffle each family's sorted unpinned tasks, first 30% held out",
        "families": families,
    }
    text = json.dumps(data, indent=1)
    # Keep each task list on one line.
    import re
    text = re.sub(r"\[[\d,\s]*\]", lambda m: "[" + ", ".join(re.findall(r"\d+", m[0])) + "]", text)
    OUT.write_text(text + "\n")
    for name, part in families.items():
        print(name, len(part["development"]), "development,", len(part["held_out"]), "held out")


if __name__ == "__main__":
    main()
