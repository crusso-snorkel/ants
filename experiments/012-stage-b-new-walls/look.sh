#!/bin/bash
# look.sh TASK SEED TURNS AT: traces a game and shows every ant at turn AT (a multiple of 32), and what the crew ran into
F=$(dirname "$0")/../../build/012/trace-$1-$2.txt; python3 "$(dirname "$0")/trace.py" $1 $2 32 $3 | cut -c1-9
grep -E "ABORT|crate at|hand-out|RESET" $F | head -5 | cut -c1-150
grep -E "^T$4 depot" $F | awk '{print $1,$4,"role",$6,"ord",$8,"who",$10,"cell",$12,"full",$15,"dock",$17,"legs",$19,"at",$21,"map",$23,"last",$25,"since",$27,"c",$33,"outs",$35, $42,$43,$44,$45}'
grep -E "^@$4 " $F
