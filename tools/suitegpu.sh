#!/bin/bash
# The regression suite with everything new switched on: every field is recorded, matched and drawn by the graphics card at High, in widescreen, halfway
# between two fields. Prints scores like suite.sh and makes one sheet of in-between pictures per stage (captures/gq_N.png). usage: suitegpu.sh [STAGE...]
cd "$(dirname "$0")/.."; export BUILD=${BUILD:-build-pgo} PR2_GFX=1,2,1,0,1,1 PR2_ALPHA=0.5 PR2_WIDE=${W:-0.75} FULL=1 PR2_BOT=1; S="${*:-2 3 4 5 6 7 8}"
run(){ N=$1; SAVE=after$((N-1)) PR2_AUTO=5300 T=${T:-560} bash tools/seg.sh gq$N stage$N 5400 60000 ${STEP:-601} 4 4 > /dev/null 2>&1; L=captures/gq$N/parappa2.log
  echo "stage $N: $(grep -c '^\[auto\] song' $L) songs, $(grep '^\[score\]' $L | sort -t' ' -k5 -n | awk '{if($5>m)m=$5} END{print "best score", m}'), $(grep -q '^\[auto\] saved' $L && echo saved || echo NOT SAVED), faults $(grep -cE 'FATAL|CRASH' $L), $(grep -c . captures/gq$N/motion.txt) fields matched"; ASPECT=1.7778 python tools/view.py captures/gq_$N.png 380 5 0,0,1,1 $(ls captures/gq$N/g*_050.bmp | head -60); }
set -- $S; while [ $# -gt 0 ]; do run $1 & [ -n "$2" ] && run $2 & wait; shift; [ $# -gt 0 ] && shift; done
