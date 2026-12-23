#!/bin/bash
# engine-final.sh: after final.sh, the same games in the real engine: new walls c and b, and the 42 layouts from 3000 on. Four engines at a time.
cd "$(dirname "$0")"; O=results; T=$(mktemp -d); P=../../build/012/final.cpp
one() { split -n r/$3 -a 1 $O/final-$1.jsonl $T/$1- 2>/dev/null || python3 - $O/final-$1.jsonl $T/$1- $3 <<'P'
import sys
l = open(sys.argv[1]).readlines(); n = int(sys.argv[3])
for i in range(n): open(sys.argv[2] + "abcdefgh"[i], "w").writelines(l[i::n])
P
  for f in $T/$1-?; do python3 engine.py $P ${2:+--boards $2} $f > $f.out 2> $f.err & done; wait
  cat $T/$1-?.err; cat $T/$1-?.out > $O/engine-$1.jsonl; echo "$1 $(wc -l < $O/engine-$1.jsonl)"; }
one walls-c $O/walls-c.jsonl 4; one walls-b $O/walls-b.jsonl 4; one dev-3000 "" 4
echo ENGINE DONE
