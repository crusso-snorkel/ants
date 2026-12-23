#!/bin/bash
# sanitize.sh [SET...]: the gate before every freeze. With SETs (d many ...) only those boards, for sets that nothing may play before.
# Whole games of 20,000 turns with address and undefined-behaviour checks, on every set of
# boards and every fault. In "short" and "short-walls"
# the minified program plays each turn too, in the same binary, and must do and remember the same (final.sh does this for every game, without
# the memory checks). Fails on a crash, a
# missing game, a turn where the two differ, a wrong tile in a kept map or an early done(). Solving is not judged here.
cd "$(dirname "$0")"; O=results/sanitized; export SAN_O=-O2; SETS=${*:-a b c d many}; for s in $SETS; do rm -f $O-walls-$s.jsonl; done; [ $# = 0 ] && rm -f $O-*.jsonl; DEV=1,3,4,8,9,10,12,13,15,16,17,18,19,20
want=0; bad=0
go() { local name=$1 games=$2; shift 2; want=$((want + games)); python3 run.py --quiet --full --sanitize --name san "$@" --out $O-$name.jsonl > /tmp/san-$name.txt 2>&1 || { echo "FAIL $name: $(tail -3 /tmp/san-$name.txt)"; bad=1; }; echo "$name $(tail -1 /tmp/san-$name.txt)"; }
for s in $SETS; do go walls-$s $(wc -l < results/walls-$s.jsonl) 1 --boards results/walls-$s.jsonl; done
if [ $# = 0 ]; then
go short 14 1 --first 7100 --tasks $DEV --short
python3 - > /tmp/short-walls.jsonl <<'E3'
import json
for kind in ("narrow3", "narrow5", "mid4", "mid6", "wide5"): print(next(l for f in "db" for l in open(f"results/walls-{f}.jsonl") if json.loads(l)["kind"] == kind), end="")
E3
go short-walls 5 1 --boards /tmp/short-walls.jsonl --short
go dev 28 2 --first 7000 --tasks $DEV
go reset 5 1 --first 6000 --tasks 12,13,16,18,20 --env RESET_AT=3328
go painted 4 1 --first 6000 --tasks 13,16,18,20 -DTEST_SICK=1500 --env PAINTED=9
go pack 3 1 --first 6000 --tasks 16,18,20 -DTEST_PACK=1
go giveup 3 1 --first 6000 --tasks 13,17,20 -DTEST_GIVEUP=40
go lost 6 2 --first 6000 --tasks 15,17,20 -DTEST_LOST=2000
go sick 2 1 --first 6000 --tasks 13,18 -DTEST_SICK=1500
go no-route 3 1 --tasks 3,9,10 -DTEST_NO_ROUTE=3
go plan-bits 3 1 --tasks 3,9,10 -DTEST_PLAN_BITS=200
go legs 4 1 --tasks 13,16,17,20 "-DTEST_LEGS=(cut?10:MOST_ROUTE)"
go stranded 3 1 --first 6000 --tasks 13,16,20 -DTEST_STRANDED=2000
go bearer 2 1 --first 6000 --tasks 16,20 -DTEST_BEARER
go keeper 2 1 --first 6000 --tasks 16,20 -DTEST_KEEPER
python3 limits.py > /tmp/san-limits.txt 2>&1 && ! grep -qi "error" /tmp/san-limits.txt || { echo "FAIL limits: $(tail -2 /tmp/san-limits.txt)"; bad=1; }
fi
python3 - $want ${*:+$(printf 'walls-%s ' $SETS)} <<'E2' || bad=1
import glob, json, sys
rows = [(f, json.loads(l)) for f in (["results/sanitized-" + a + ".jsonl" for a in sys.argv[2:]] or sorted(glob.glob("results/sanitized-*.jsonl"))) for l in open(f)]; wrong = []
for f, r in rows:
    why = "crashed" if r.get("crashed") is not None else "stopped early" if r["stopped"] or not (r["solved"] or r["early_done"] or r["turns"] >= 20000) else "early done" if r["early_done"] else "short form differs" if r["short_differs"] else "wrong map" if r["wrong"] else "too big" if r["peak_bytes"] > 1024 else "invalid" if r["invalid"] else ""
    if why: wrong.append((f, r["task"], r.get("seed"), why, str(r.get("crashed", ""))[-300:]))
for w in wrong: print("FAIL", *w)
print(len(rows), "games of", sys.argv[1], "failures", len(wrong)); sys.exit(bool(wrong) or len(rows) != int(sys.argv[1]))
E2
[ $bad = 0 ] && echo SANITIZED || { echo NOT CLEAN; exit 1; }
