#!/usr/bin/env python3
"""Deepest stack of one call of the depot probe, natively: each step() runs on a painted stack of its own. All development boards as they are."""
import concurrent.futures
from boards import *
s = single("sim.cpp")
s = s.replace("int main(int argc, char **argv) {", """#include <pthread.h>
static Action result_; static unsigned char area[1 << 20] __attribute__((aligned(16384))); static int deepest = 0;
static void *one(void *) { result_ = step(); return nullptr; }
static Action measured() { memset(area, 0xA5, sizeof area); pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstack(&a, area, sizeof area); pthread_t t; if (pthread_create(&t, &a, one, nullptr)) abort(); pthread_join(t, nullptr); size_t i = 0; while (i < sizeof area && area[i] == 0xA5) i++; deepest = std::max(deepest, (int)(sizeof area - i)); return result_; }
int main(int argc, char **argv) {""", 1).replace("act[i] = step();", "act[i] = measured();", 1)
i = s.rindex("fflush(stdout);"); s = s[:i] + '    printf("deepest %d\\n", deepest);\n' + s[i:]
f = OUT / "stack.cpp"; f.write_text(s)
subprocess.run(["clang++", "-std=c++17", "-w", "-O2", "-I", ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "-I", ROOT / "tests/unit", f, "-o", OUT / "stack"], check=True)
def go(t):
    return t, int(subprocess.run([OUT / "stack"], input=text(t, board(t), 6000), text=True, capture_output=True, check=True).stdout.split()[-1])
with concurrent.futures.ThreadPoolExecutor(8) as p: print(json.dumps({"stack_bytes_native": dict(p.map(go, DEV))}))
