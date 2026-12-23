#!/bin/bash
# sanitize.sh: whole games with address and undefined-behaviour checks, on every kind of board and fault. Any line with "crashed" is a bug.
R="python3 run.py --quiet --sanitize"; O=results/sanitized
$R 1 --boards results/walls-b.jsonl --name sanb --out $O-walls-b.jsonl
$R 1 --boards results/walls-a.jsonl --name sana --out $O-walls-a.jsonl
$R 3 --first 7000 --tasks 1,3,4,8,9,10,12,13,15,16,17,18,19,20 --name sand --out $O-dev.jsonl
$R 1 --first 6000 --tasks 16,18,20 -DTEST_PACK=1 --name sanp --out $O-pack.jsonl
$R 1 --first 6000 --tasks 13,17,20 -DTEST_GIVEUP=40 --name sang --out $O-giveup.jsonl
$R 2 --first 6000 --tasks 15,17,20 -DTEST_LOST=2000 --name sanl --out $O-lost.jsonl
$R 1 --first 6000 --tasks 13,18 -DTEST_SICK=1500 --name sans --out $O-sick.jsonl
$R 1 --tasks 3,9,10 -DTEST_NO_ROUTE=3 --name sann --out $O-no-route.jsonl
grep -l '"crashed"' $O-*.jsonl
echo SANITIZED
