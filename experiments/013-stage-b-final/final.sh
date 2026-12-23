#!/bin/bash
# final.sh: every test of the frozen build build/013/final.cpp, once, with all 20,000 turns. Natively first, then the engine (engine-final.sh).
# The unseen boards (walls-e, walls-many-e) come first, played by version 4 as well.
cd "$(dirname "$0")"; R="python3 run.py --full --quiet --short"; O=results; V4=../012-stage-b-new-walls/solver
python3 minify.py > $O/size.json; cmp ../../build/013/small.cpp ../../build/013/final.cpp || exit 1
for b in e many-e; do
  $R 1 --boards $O/walls-$b.jsonl --name fin --out $O/final-walls-$b.jsonl
  $R 1 --boards $O/walls-$b.jsonl --source $V4 --name fin4 --out $O/final-walls-$b-v4.jsonl
done
echo UNSEEN
for b in d many c b a; do $R 1 --boards $O/walls-$b.jsonl --name fin --out $O/final-walls-$b.jsonl; done
$R 24 --tasks 1,3,4,8,9,10 --name fin --out $O/final-small.jsonl
for f in 3000:6 4000:6 5000:12 7000:6 20000:12; do $R ${f#*:} --first ${f%:*} --tasks 13,15,16,17,18,19,20 --name fin --out $O/final-dev-${f%:*}.jsonl; done
$R 100 --first 3000 --tasks 12 --name fin --out $O/final-12-3000.jsonl
$R 100 --first 5000 --tasks 12 --name fin --out $O/final-12-5000.jsonl
echo LAYOUTS
for p in sick giveup lost pack gap forced stranded bearer keeper slow painted legs; do python3 votes.py $p; done > $O/votes.txt 2>&1
echo VOTES
for t in 3840 5888; do $R 1 --boards $O/late-boards.jsonl --env RESET_AT=$t --name fin --out $O/late-reset-$t.jsonl; done
$R 5 --first 5000 --tasks 17,20 --env RESET_AT=4864 --name fin --out $O/late-reset-dev.jsonl
for n in 1 2 3; do $R 4 --tasks 1,3,4,8,9,10 -DTEST_NO_ROUTE=$n --name nr$n --out $O/no-route-$n.jsonl; done
$R 1 --boards $O/no-plan-boards.jsonl --name fin --out $O/no-route-boards.jsonl
for l in 10 20; do $R 1 --boards $O/cut-boards.jsonl "-DTEST_LEGS=(cut?$l:MOST_ROUTE)" --name cut --out $O/cut-walls-$l.jsonl; done
python3 paint.py > $O/paint.txt
python3 memory.py --stack > $O/stack.json
python3 memory.py > $O/pages.json
echo ALL DONE
