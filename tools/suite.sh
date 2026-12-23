#!/bin/bash
# Regression suite: plays every stage from its saved starting point, two at a time, and prints one line each. Needs captures/fix/after1..7.
cd "$(dirname "$0")/.."; export BUILD=${BUILD:-build-lto}
run(){ N=$1; P=$((N-1)); PR2_BOT=1 PR2_AUTO=5300 SAVE=after$P T=100 bash tools/seg.sh q$N stage$N 60000 60000 60000 4 4 > /dev/null 2>&1; L=captures/q$N/parappa2.log
  echo "stage $N: $(grep -c '^\[auto\] song' $L) songs, $(grep '^\[score\]' $L | sort -t' ' -k5 -n | awk '{if($5>m)m=$5} END{print "best score", m}'), $(grep -q '^\[auto\] saved' $L && echo saved || echo NOT SAVED), slow intervals $(grep '^\[rate\]' $L | awk '$5<290' | wc -l), faults $(grep -cE 'FATAL|CRASH' $L)$(grep -E '^FATAL|^CRASH' $L | head -1)"; }
for p in "2 3" "4 5" "6 7" "8"; do for n in $p; do run $n & done; wait; done
