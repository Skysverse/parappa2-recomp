#!/bin/bash
# Build tests/stageN.txt from a list of map steps and film the walk. usage: route.sh N step step ...   (starts from the save after stage N-1)
cd "$(dirname "$0")/.."; N=$1; shift
{ grep start tests/stage1_full.txt | head -8; for f in 2800 2960 3120 3280 3440; do echo "$f $((f+4)) cross"; done; f=4000; for d in "$@"; do echo "$f $((f+4)) $d"; f=$((f+140)); done; echo "$((f+60)) $((f+64)) cross"; echo "$((f+220)) $((f+224)) cross"; } > tests/stage$N.txt
BUILD=build-lto SAVE=after$((N-1)) bash tools/seg.sh map stage$N 3960 $((f+240)) ${STEP:-70} ${DIV:-3} 4
