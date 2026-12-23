#!/bin/bash
# Graphics card time for one moment of the game at several qualities. usage: gputime.sh NAME SCRIPT|- SAVE|- FROM TO STEP QUALITY...   (quality: sx,sy,msaa,original,filter)
cd "$(dirname "$0")/.."; N=$1 S=$2 V=$3 F=$4 T0=$5 ST=$6; shift 6; [ "$V" != - ] && export SAVE=$V; export BUILD=${BUILD:-build-pgo} PR2_GFXTIME=1 PR2_NAV_UNTIL=$((F-20)) FULL=1 T=50
for q in "$@"; do PR2_GFX=$q bash tools/seg.sh gt_$N $S $F $T0 $ST 8 4 > /dev/null; grep '^\[gpu\]' captures/gt_$N/parappa2.log; done
