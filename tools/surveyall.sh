#!/bin/bash
# Survey the whole game, two segments at a time; merged result in captures/gstat_all.txt
cd "$(dirname "$0")/.."; export PR2_BOT=1 T=${T:-110}
seg(){ bash tools/survey.sh "$@"; }
cut(){ seg sv_c$1 stage$1 after$(($1-1)) 5000 40000; }; song(){ PR2_AUTO=5300 seg sv_s$1 stage$1 after$(($1-1)) 5000 60000; }
cut 3 & song 2 & wait; cut 4 & song 3 & wait; cut 5 & song 4 & wait; cut 6 & song 5 & wait; cut 7 & song 6 & wait; cut 8 & song 7 & wait
PR2_WATCH_END=1 song 8 & SAVE=after8 seg sv_vs vscom after8 2500 40000 & wait; seg sv_vs2 vs2p after8 2500 40000 & seg sv_opt options - 2500 6000 & wait; seg sv_rep replay_load replay 2500 20000 & PR2_AUTO=5300 seg sv_s1 stage1_full - 5000 60000 & wait
cat captures/sv_*/gstat.txt | python -c "
import sys,re,collections
c=collections.Counter()
for l in sys.stdin:
    m=re.match(r'\s*(\d+) first\s+\d+\s+(.*)',l)
    if m: c[m.group(2)]+=int(m.group(1))
open('captures/gstat_all.txt','w').write(''.join(f'{n:9d} {k}\n' for k,n in sorted(c.items())))"
