#!/bin/bash
# Real-time timing of each stage from its intro cutscene on, nothing skipped. usage: rtall.sh SECONDS STAGE...   (needs captures/fix/after0..7; stage 1 starts without a save)
cd "$(dirname "$0")/.."; S=$1; shift; export PR2_BOT=1 BUILD=${BUILD:-build-lto}; unset PR2_AUTO
for n in "$@"; do SC=stage$n; SV=after$((n-1)); [ $n = 1 ] && { SC=stage1_full; SV=; }
  SAVE=$SV SCRIPT=$SC bash tools/rt.sh $S 60 4700 > captures/rt/out_$n.txt 2>&1; cp captures/rt/frametimes.csv captures/rt/ft_$n.csv; cp captures/rt/presents.csv captures/rt/pr_$n.csv 2>/dev/null; cp captures/rt/parappa2.log captures/rt/log_$n.txt
  echo "stage $n: $(grep -E '^presented' captures/rt/out_$n.txt) | $(grep average captures/rt/out_$n.txt) | $(grep '^work' captures/rt/out_$n.txt) | $(grep -o 'over 20 ms.*' captures/rt/out_$n.txt) | $(grep queue captures/rt/out_$n.txt)"; done
