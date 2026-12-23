#!/bin/bash
# How early or late can presses be? Plays the first practice with shifted presses. usage: window.sh TICKS TICKS ...
cd "$(dirname "$0")/.."; one(){ PR2_BOT=1 PR2_BOT_OFFSET=$1 BUILD=build-lto T=30 bash tools/seg.sh w$1 song1 6200 6200 6200 4 4 > /dev/null; echo "offset $1 ticks: $(grep -c 'last line +' captures/w$1/parappa2.log) lines judged, final $(grep '^\[score\]' captures/w$1/parappa2.log | tail -1 | grep -o 'total [-0-9]*')"; }
while [ $# -gt 0 ]; do one $1 & [ -n "$2" ] && one $2 & wait; shift; [ $# -gt 0 ] && shift; done
