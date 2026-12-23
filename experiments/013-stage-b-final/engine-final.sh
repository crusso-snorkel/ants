#!/bin/bash
# engine-final.sh: after final.sh, the same games in the real engine: new walls e, many-e, d, many, c and b, the 42 layouts from 3000 on, 20:7002 and 18:5010.
# Four engines at a time.
cd "$(dirname "$0")"; O=results; T=$(mktemp -d); P=../../build/013/final.cpp
one() { split -n r/$3 -a 1 $O/final-$1.jsonl $T/$1- 2>/dev/null || python3 - $O/final-$1.jsonl $T/$1- $3 <<'P'
import sys
l = open(sys.argv[1]).readlines(); n = int(sys.argv[3])
for i in range(n): open(sys.argv[2] + "abcdefgh"[i], "w").writelines(l[i::n])
P
  for f in $T/$1-?; do python3 engine.py $P ${2:+--boards $2} $f > $f.out 2> $f.err & done; wait
  cat $T/$1-?.err; cat $T/$1-?.out > $O/engine-$1.jsonl; echo "$1 $(wc -l < $O/engine-$1.jsonl)"; }
for b in e many-e d many; do one walls-$b $O/walls-$b.jsonl 4; done; one walls-c $O/walls-c.jsonl 4; one walls-b $O/walls-b.jsonl 4; one dev-3000 "" 4
python3 - <<'P'                                   # the two layouts that failed in version 3
import json
r = [x for f in ("5000", "7000") for x in map(json.loads, open(f"results/final-dev-{f}.jsonl")) if (x["task"], x["seed"]) in ((20, 7002), (18, 5010))]
open("results/final-named.jsonl", "w").write("".join(json.dumps(x) + "\n" for x in r))
P
one named "" 2
echo ENGINE DONE
