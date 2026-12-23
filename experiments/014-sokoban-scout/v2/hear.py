"""When do the ants of a development maze learn that there are more than four of them? For the wait before a team of four decides that it plays Sokoban.
hear.py LAYOUTS   native games of the committed solver with the simulator of experiment 013: layout 0 is the board's own, the others give the starts to other ant IDs. Stops when all of ants 0-3 know. Writes hear.jsonl."""
import json, pathlib, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parents[2]; sys.dont_write_bytecode = True
sys.path[:0] = [str(ROOT / "experiments/013-stage-b-final"), str(ROOT / "experiments/009-stage-b-protocol")]
import boards, minify
MAZES = [1, 3, 4, 8, 9, 10, 12, 13, 15, 16, 17, 18, 19, 20]
for t in MAZES: assert t in boards.MAZE["development"] and t not in boards.MAZE["held_out"]
TMP = ROOT / "scratch/014"; plain = minify.plain(ROOT / "src", ["TEST_REPORT"]); a = "inline Action giveUp() { me.abort = 1; return wait(); }\n"; assert plain.count(a) == 1
(TMP / "maze.hpp").write_text(plain.replace(a, a + "static int abortLine;\n"))
s = (ROOT / "experiments/013-stage-b-final/sim.cpp").read_text()
def once(old, new): global s; assert s.count(old) == 1, old; s = s.replace(old, new)
once("act[i] = step();", "act[i] = step(); hear(i, T, n);")
once("struct Crate {", '''static struct { int first[64], only[64], whole[64], wrong, together, longest, run, alone; unsigned roster[64]; int frame[64], done[64], phase[64]; } H;
static void hear(int i, int T, int n) {
  H.roster[i] = me.roster; H.frame[i] = me.frame; H.done[i] = me.whole; H.phase[i] = me.phase;
  if (me.whole && !(me.roster >> 4)) H.alone++;                     // a finished map without having heard of an ant 4 or higher
  if (i < 4 && me.roster >> 4 && !H.first[i]) H.first[i] = T;
  if (i < 4 && me.roster == 15) { if (!H.only[i]) H.only[i] = T; H.wrong++; if (me.whole && !H.whole[i]) H.whole[i] = T; }
  if (i == 3) { bool all = true, agree = true; for (int k = 0; k < 4; k++) { all = all && H.roster[k] == 15; agree = agree && H.frame[k] == H.frame[0] && H.done[k]; } H.together += all; H.run = all && agree ? H.run + 1 : 0; if (H.run > H.longest) H.longest = H.run; }
  if (i == n - 1) { bool all = true; for (int k = 0; k < 4; k++) all = all && H.first[k]; if (all || T >= 6000) { printf("{\\"turn\\": %d, \\"knows_of_more\\": [%d, %d, %d, %d], \\"exactly_four\\": [%d, %d, %d, %d], \\"exactly_four_and_whole\\": [%d, %d, %d, %d], \\"all_think_four\\": %d, \\"false_team\\": %d, \\"finished_unaware\\": %d}\\n", T, H.first[0], H.first[1], H.first[2], H.first[3], H.only[0], H.only[1], H.only[2], H.only[3], H.whole[0], H.whole[1], H.whole[2], H.whole[3], H.together, H.longest, H.alone); fflush(stdout); _Exit(0); } }
}
struct Crate {''')
(TMP / "hear.cpp").write_text(s)
subprocess.run(["clang++", "-std=c++17", "-w", "-O2", "-DWITH_DEPOT", f'-DPROGRAM="{TMP}/maze.hpp"', "-I", minify.CPP if hasattr(minify, "CPP") else ROOT / "kit_ants_v0.15.0/services/engine/engine/cpp", "-I", ROOT / "tests/unit", TMP / "hear.cpp", "-o", TMP / "hear"], check=True)
def go(j):
    t, seed = j; b = boards.board(t)
    if seed: random.Random(1000 * t + seed).shuffle(b["fixedStarts"])
    r = subprocess.run([TMP / "hear"], input=boards.text(t, b, 6000), text=True, capture_output=True, timeout=100); return {"task": t, "seed": seed, "ants": len(b["fixedStarts"]), **json.loads(r.stdout.splitlines()[-1])}
with ThreadPoolExecutor(10) as pool: rows = list(pool.map(go, [(t, s) for t in MAZES for s in range(int(sys.argv[1]))]))
(HERE / "hear.jsonl").write_text("".join(json.dumps(r) + "\n" for r in rows))
print("maze ants | own layout: last of ants 0-3 to hear of a fifth | all layouts: most, | most turns between knowing exactly four and hearing of a fifth | the same with a finished map | false teams")
for t in MAZES:
    q = [r for r in rows if r["task"] == t]; gap = lambda r, k: max([f - e for f, e in zip(r["knows_of_more"], r[k]) if e and f], default=0)
    print(t, q[0]["ants"], "|", max(q[0]["knows_of_more"]), "|", max(max(r["knows_of_more"]) for r in q), "|", max(gap(r, "exactly_four") for r in q), "|", max(gap(r, "exactly_four_and_whole") for r in q), "|", max(r["false_team"] for r in q), max(r["all_think_four"] for r in q), "| finished map unaware", sum(r["finished_unaware"] for r in q), "| never", sum(0 in r["knows_of_more"] for r in q))
