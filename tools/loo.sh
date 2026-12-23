#!/bin/bash
# In-between quality: rebuild every second field and compare. usage: loo.sh NAME SCRIPT|- SAVE|- FROM TO [THRESHOLD]   (captures/NAME/loo.txt, r/b picture pairs)
cd "$(dirname "$0")/.."; [ "$3" != - ] && export SAVE=$3; rm -f captures/$1/[rb]0*.bmp captures/$1/loo.txt; export BUILD=${BUILD:-build-pgo} PR2_GFX=${Q:-1,2,1,0,1} PR2_LOO=${6:-14} PR2_NAV_UNTIL=$(($4-20)) FULL=1; T=${T:-58} bash tools/seg.sh $1 $2 $4 $5 1000000 2 2 > captures/$1.txt 2>&1; python tools/loo.py captures/$1/loo.txt
