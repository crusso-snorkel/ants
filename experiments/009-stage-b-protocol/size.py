#!/usr/bin/env python3
"""Source, WASM and memory of stage A and the depot probe in one program (engine container must run). Both step() functions are kept, chosen by a value the compiler cannot know."""
import concurrent.futures, json
from boards import *
seen = set(); a = build.clean(build.inline(ROOT / "src/main.cpp", seen), []); d = build.clean(build.inline(HERE / "depot.cpp", seen), [])
a = "\n".join(a).replace("Action step() {", "Action stepA() {"); d = "\n".join(d).replace("Action step() {", "Action stepB() {")
whole = a + "\n" + d + "\nAction step() { return memory[\"0\"] & 1 << 30 ? stepB() : stepA(); }\n"
node = ["docker", "exec", "-i", "kit_ants_v0150-engine-1", "node"]
def go(pad):
    s = whole.replace("Action step() {", f"static unsigned char pad[{pad}];\nAction step() {{ pad[memory[\"1\"] & 1023] = 1; if (pad[memory[\"2\"] & 1023]) return wait();") if pad else whole
    r = subprocess.run([*node, "engine/cpp/compile.js"], input=s.encode(), capture_output=True)
    if r.returncode: return pad, 0, r.stderr.decode()[-1500:]
    q = subprocess.run([*node, "--input-type=module", "-e", "import {initialPages} from '/srv/engine/cpp/linear-memory.js';const c=[];for await(const x of process.stdin)c.push(x);console.log(initialPages(Buffer.concat(c)))"], input=r.stdout, capture_output=True)
    return pad, len(r.stdout), int(q.stdout)
with concurrent.futures.ThreadPoolExecutor(3) as p: rows = list(p.map(go, [0, 1024, 2048, 4096, 8192]))
print(json.dumps({"stage_a_bytes": len(a) + 1, "with_depot_bytes": len(whole.encode()), "pad_wasm_pages": rows}))
