"""Makes staged.cpp's input and runs it on the development boards, all at once. Writes staged.jsonl."""
import json, subprocess
from concurrent.futures import ThreadPoolExecutor
from solve import *
exe2 = ROOT / "scratch/014/staged"; subprocess.run(["clang++", "-std=c++17", "-O2", "-w", "staged.cpp", "-o", exe2], check=True)
def go2(job):
    t, c = job
    try: r = subprocess.run([exe2], input=text(t, c), text=True, capture_output=True, timeout=55); return r.stdout or json.dumps({"task": str(t), "solved": False, "note": f"exit {r.returncode}"}) + "\n"
    except subprocess.TimeoutExpired: return json.dumps({"task": str(t), "solved": False, "note": "55 seconds"}) + "\n"
with ThreadPoolExecutor(8) as pool: lines = list(pool.map(go2, [(t, c) for c in ((2, 10, 300000), (5, 10, 300000)) for t in SOKOBAN]))
open("staged.jsonl", "w").writelines(lines)
for l in lines: r = json.loads(l); print({k: v for k, v in r.items() if k not in ("to", "each_leg")})
