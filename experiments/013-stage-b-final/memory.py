#!/usr/bin/env python3
"""memory.py [--stack] [N...]: start pages and WASM bytes in the engine container with N planner states (default 16384 24576 32768), room left in the
start pages, the largest static arrays, and with --stack the deepest stack of whole native games on the development mazes."""
import concurrent.futures, json, re, subprocess, sys
import minify, run, boards
from minify import OUT, CPP, ROOT, HERE
node = ["docker", "exec", "-i", "kit_ants_v0150-engine-1", "node"]
def pages(s):
    r = subprocess.run([*node, "engine/cpp/compile.js"], input=s.encode(), capture_output=True)
    if r.returncode: return 0, r.stderr.decode()[-800:]
    q = subprocess.run([*node, "--input-type=module", "-e", "import {initialPages} from '/srv/engine/cpp/linear-memory.js';const c=[];for await(const x of process.stdin)c.push(x);console.log(initialPages(Buffer.concat(c)));"], input=r.stdout, capture_output=True, check=True)
    return len(r.stdout), int(q.stdout)
def pad(s, n): return s if not n else re.sub(r"Action step\(\)\{", f'static unsigned char pad_[{n}];Action step(){{pad_[memory["1"]&1023]=1;if(pad_[memory["2"]&1023])return wait();', s, count=1)
def stack():
    s = (HERE / "sim.cpp").read_text().replace("int main(int argc, char **argv) {", """#include <pthread.h>
static Action result_; static unsigned char area[1 << 20] __attribute__((aligned(16384))); static int deepest = 0;
static void *one(void *) { result_ = step(); return nullptr; }
static Action measured() { memset(area, 0xA5, sizeof area); pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstack(&a, area, sizeof area); pthread_t t; if (pthread_create(&t, &a, one, nullptr)) abort(); pthread_join(t, nullptr); int i = 0; while (area[i] == 0xA5) i++; if ((int)sizeof area - i > deepest) deepest = sizeof area - i; return result_; }
int main(int argc, char **argv) {""", 1).replace("act[i] = step();", "act[i] = measured();", 1)
    i = s.rindex("}"); (OUT / "stack.cpp").write_text(s[:i] + ' fprintf(stderr, "deepest %d\\n", deepest); }\n'); run.build(name="p"); (OUT / "stack.hpp").write_text((OUT / "p.hpp").read_text())
    subprocess.run(["clang++", "-std=c++17", "-w", "-O2", "-DWITH_DEPOT", f'-DPROGRAM="{OUT}/stack.hpp"', "-I", CPP, "-I", ROOT / "tests/unit", OUT / "stack.cpp", "-o", OUT / "stack"], check=True)
    go = lambda t: (t, int(subprocess.run([OUT / "stack"], input=boards.text(t, boards.board(t), 20000), text=True, capture_output=True, check=True).stderr.split()[-1]))
    with concurrent.futures.ThreadPoolExecutor(8) as p: return dict(p.map(go, boards.DEV))
if __name__ == "__main__":
    a = sys.argv[1:]; r = {}
    if "--stack" in a: r["stack"] = stack()
    else:
        sizes = [int(x) for x in a] or [16384, 24576, 32768]
        jobs = [(n, k) for n in sizes for k in (0, 16384, 32768, 49152)]
        def one(j): s = minify.shorten(HERE / "solver", [f"PLAN_STATES={j[0]}"])[0]; return pages(pad(s, j[1]))
        src = [pad(minify.shorten(HERE / "solver", [f"PLAN_STATES={n}"])[0], k) for n, k in jobs]
        with concurrent.futures.ThreadPoolExecutor(4) as p: got = list(p.map(pages, src))
        for n in sizes: r[n] = {k: g for (m, k), g in zip(jobs, got) if m == n}
    print(json.dumps(r))
