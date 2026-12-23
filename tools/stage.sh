#!/bin/bash
# Play stage N from the save made after stage N-1, save, and keep the result as captures/fix/afterN. usage: stage.sh N [STEP] [FROM] [TO]
cd "$(dirname "$0")/.."; N=$1; P=$((N-1))
PR2_BOT=1 PR2_AUTO=4600 SAVE=after$P T=${T:-58} bash tools/seg.sh s$N stage$N ${3:-4260} ${4:-60000} ${2:-1500} ${DIV:-4} ${COLS:-6}
grep -E '^\[auto\]|FATAL|CRASH' captures/s$N/parappa2.log; grep -E '^\[score\]' captures/s$N/parappa2.log | tail -1
S=$(ls -dt captures/s$N/saves-* | head -1)
if grep -q '^\[auto\] saved' captures/s$N/parappa2.log; then mkdir -p captures/fix/after$N; cp -r "$S/." captures/fix/after$N/; echo "stage $N saved -> captures/fix/after$N"; else echo "stage $N: no save"; fi
