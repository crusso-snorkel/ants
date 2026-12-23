#!/bin/bash
# pos.sh TASK-SEED FROM TO ANT...  positions from a trace
F=$(dirname "$0")/../../build/013/trace-$1.txt; from=$2; to=$3; shift 3
for a in "$@"; do echo -n "ant $a: "; grep '^@' $F | awk -v a=$a -v f=$from -v t=$to '{T=substr($1,2)+0; if (T>=f && T<=t) for(i=2;i<=NF;i++) if (index($i,a":")==1) {split($i,q,"("); printf "%s ", substr(q[2],1,length(q[2])-1)}}'; echo; done
