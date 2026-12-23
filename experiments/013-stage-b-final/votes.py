#!/usr/bin/env python3
"""votes.py PART...  Things go wrong on purpose, and the ants must vote their own way to a reset. Every ant calls reset() by itself here;
nothing is forced, except in part "forced". Prints the turns from the trouble to the reset. Parts: see PARTS"""
import json, sys, time, run
S = range(5); D = lambda *a: [f"{x}" for x in a]
PARTS = {
 "sick":   [(["TEST_SICK=1500"], (), [13, 16, 18, 20]), (["TEST_SICK=2500"], (), [15, 17, 19])],
 "giveup": [(["TEST_GIVEUP=40"], (), [13, 15, 17, 19]), (["TEST_GIVEUP=300"], (), [12, 16, 18, 20])],
 "pack":   [(["TEST_PACK=1"], (), [15, 16, 18]), (["TEST_PACK=2"], (), [17, 19, 20]), (["TEST_PACK=3"], (), [18, 19, 20])],
 "lost":   [(["TEST_LOST=600"], (), [13, 16, 19]), (["TEST_LOST=2000"], (), [15, 17, 18, 20])],
 "gap":    [(["TEST_PLAN_BITS=200"], (), [1, 3, 4, 8, 9, 10])],
 "stranded": [(["TEST_STRANDED=3000"], (), [13, 16, 18, 20]), (["TEST_STRANDED=1500"], (), [15, 17, 19])],
 "bearer": [(["TEST_BEARER"], (), [15, 16, 18, 20])],
 "keeper": [(["TEST_KEEPER"], (), [13, 16, 18, 20])],
 "slow":   [(["TEST_SICK=1500", "TEST_SLOW=700"], (), [13, 16, 18, 20])],
 "painted": [(["TEST_SICK=1500"], ("PAINTED=9",), [13, 16, 18, 20]), (["TEST_GIVEUP=40"], ("PAINTED=9",), [15, 17, 19])],
 "legs":   [(["TEST_LEGS=(cut?10:MOST_ROUTE)"], (), [13, 16, 17, 20])],
 "forced": [([], ("RESET_AT=1536",), [13, 16, 20]), ([], ("RESET_AT=3328",), [15, 17, 18, 19])],
}
for part in sys.argv[1:]:
    for d, e, tasks in PARTS[part]:
        name = run.build(defines=d, short=True); t0 = time.time()
        rows = run.many([(t, 6000 + s) for t in tasks for s in S], lambda t, s: run.play(name, t, s, 20000, (*e, "QUIET=0")))
        with open(run.HERE / f"results/votes-{part}.jsonl", "a" if d != PARTS[part][0][0] or e != PARTS[part][0][1] else "w") as f:
            for r in rows: f.write(json.dumps({"test": d + list(e), **r}) + "\n")
        for t in tasks:
            q = [r for r in rows if r["task"] == t]; w = sorted(r["first_reset"] - r["trouble"] for r in q if r.get("trouble") and r.get("first_reset"))
            print(*d, *e, f"maze {t}: solved {sum(r['solved'] > 0 for r in q)}/{len(q)}, had trouble {sum(r.get('trouble', 0) > 0 for r in q)}, reset {sum(r.get('resets', 0) > 0 for r in q)}, resets {sum(r.get('resets', 0) for r in q)}, trouble to reset {w}, votes needed {sorted(r.get('votes', 0) for r in q)}, switched {sum(r.get('switched', 0) > 0 for r in q)}, turns {sorted(r['solved'] for r in q)}, lost {sum(r.get('lost', 0) for r in q)} wrong {sum(r.get('wrong', 0) for r in q)}, desync {sum(r.get('desync', 0) for r in q)}")
        print(f"  {time.time() - t0:.0f} s", flush=True)
