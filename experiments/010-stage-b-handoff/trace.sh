#!/bin/bash
# trace.sh TURNS EVERY TASK:SEED...  traces games side by side
turns=$1; every=$2; shift 2
for g in "$@"; do python3 "$(dirname "$0")/trace.py" ${g%:*} ${g#*:} $every $turns | cut -c1-60 & done; wait
