#!/usr/bin/env python3
"""trace.py TASK SEED EVERY [TURNS]: one traced native game (run.py must have built build/010/p first). The trace goes to build/010/trace-TASK-SEED.txt."""
import os, random, subprocess, sys
import proto, boards
from proto import OUT
t, s, every = map(int, sys.argv[1:4]); b = boards.board(t)
if s: random.Random(1000 * t + s).shuffle(b["fixedStarts"])
r = subprocess.run([OUT / os.environ.get("BIN", "p"), str(every)], input=boards.text(t, b, int(sys.argv[4]) if len(sys.argv) > 4 else 20000), text=True, capture_output=True)
(OUT / f"trace-{t}-{s}.txt").write_text(r.stderr); print(r.stdout)
