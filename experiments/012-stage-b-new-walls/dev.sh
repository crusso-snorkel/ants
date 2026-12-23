#!/bin/bash
# dev.sh FIRST COUNT [args]: mazes 13 to 20 with COUNT layouts from FIRST on, in two halves so that each stays short
first=$1; count=$2; shift 2
python3 run.py $count --first $first --tasks 13,15,16,17 --out results/seeds-$first-a.jsonl "$@"; python3 run.py $count --first $first --tasks 18,19,20 --out results/seeds-$first-b.jsonl "$@"
