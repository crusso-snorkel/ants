#!/bin/bash
# madeup.sh KIND...: plays the made-up mazes of madeup.py and lists the unsolved ones
for k in "$@"; do python3 run.py 1 --boards ../../build/011/madeup-$k.jsonl --quiet $DEF --out results/madeup-$k$DEF.jsonl | tail -1; python3 -c "
import json
r=[json.loads(l) for l in open('results/madeup-$k$DEF.jsonl')]
print('$k solved',sum(x['solved']>0 for x in r),'of',len(r),'switched',sum(x.get('switched',0)>0 for x in r),'resets',sum(x.get('resets',0) for x in r),'early',sum(x.get('early_done',0)>0 for x in r),'wrong',sum(x.get('wrong',0) for x in r))
for x in r:
  if not x['solved']: print('  ',{a:b for a,b in x.items() if b and a not in('hash','actions','mean_ms')})
" | cut -c1-420; done
