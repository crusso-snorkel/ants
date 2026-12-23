#!/usr/bin/env python3
"""Start pages and WASM bytes of the prototype with extra static bytes (the engine container must run), its static arrays, and its stack natively."""
import concurrent.futures, json, re, subprocess, sys
import proto, small, boards
from proto import HERE, OUT, ROOT
node = ["docker", "exec", "-i", "kit_ants_v0150-engine-1", "node"]
def pages(s):
    r = subprocess.run([*node, "engine/cpp/compile.js"], input=s.encode(), capture_output=True)
    if r.returncode: return 0, r.stderr.decode()[-800:]
    q = subprocess.run([*node, "--input-type=module", "-e", "import {initialPages} from '/srv/engine/cpp/linear-memory.js';const c=[];for await(const x of process.stdin)c.push(x);console.log(initialPages(Buffer.concat(c)));"], input=r.stdout, capture_output=True, check=True)
    return len(r.stdout), int(q.stdout)
def arrays():
    f = OUT / "sizes.cpp"; f.write_text('#include <ants.hpp>\nAction step();\n' + proto.program())
    subprocess.run(["clang++", "-std=c++17", "-w", "-O2", "-c", "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", f, "-o", OUT / "sizes.o"], check=True)
    q = subprocess.run("nm -n " + str(OUT / "sizes.o") + " | c++filt", shell=True, text=True, capture_output=True, check=True).stdout
    rows = [(int(l.split()[0], 16), l.split()[1], " ".join(l.split()[2:])) for l in q.splitlines() if re.match(r"[0-9a-f]+ ", l)]
    size = {n: b - a for (a, k, n), (b, _, _) in zip(rows, rows[1:]) if k in "bBdDsS"}
    return dict(sorted(size.items(), key=lambda x: -x[1])[:34])
def stack():
    s = (HERE / "sim.cpp").read_text().replace("int main(int argc, char **argv) {", """#include <pthread.h>
static Action result_; static unsigned char area[1 << 20] __attribute__((aligned(16384))); static int deepest = 0;
static void *one(void *) { result_ = step(); return nullptr; }
static Action measured() { memset(area, 0xA5, sizeof area); pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstack(&a, area, sizeof area); pthread_t t; if (pthread_create(&t, &a, one, nullptr)) abort(); pthread_join(t, nullptr); int i = 0; while (area[i] == 0xA5) i++; if ((int)sizeof area - i > deepest) deepest = sizeof area - i; return result_; }
int main(int argc, char **argv) {""", 1).replace("act[i] = step();", "act[i] = measured();", 1)
    i = s.rindex("}"); s = s[:i] + ' fprintf(stderr, "deepest %d\\n", deepest); }\n'; (OUT / "stack.cpp").write_text(s); (OUT / "stack.hpp").write_text(proto.program())
    subprocess.run(["clang++", "-std=c++17", "-w", "-O2", "-DWITH_DEPOT", f'-DPROGRAM="{OUT}/stack.hpp"', "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "-I", ROOT / "tests/unit", OUT / "stack.cpp", "-o", OUT / "stack"], check=True)
    go = lambda t: (t, int(subprocess.run([OUT / "stack"], input=boards.text(t, boards.board(t), 7000), text=True, capture_output=True, check=True).stderr.split()[-1]))
    with concurrent.futures.ThreadPoolExecutor(8) as p: return dict(p.map(go, boards.DEV))
if __name__ == "__main__":
    s = small.shorten(proto.program()); r = {}
    pad = lambda n: s if not n else re.sub(r"Action step\(\)\{", f'static unsigned char pad_[{n}];Action step(){{pad_[memory["1"]&1023]=1;if(pad_[memory["2"]&1023])return wait();', s, 1)
    assert pad(1024) != s
    with concurrent.futures.ThreadPoolExecutor(3) as p: r["pad_wasm_pages"] = dict(zip([0, 2048, 4096, 8192, 16384], p.map(lambda n: pages(pad(n)), [0, 2048, 4096, 8192, 16384])))
    r["static"] = arrays(); r["static_total"] = sum(r["static"].values()); r["stack"] = stack() if "--stack" in sys.argv else None
    print(json.dumps(r))
