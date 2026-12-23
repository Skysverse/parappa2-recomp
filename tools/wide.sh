#!/bin/bash
# Widescreen contact sheet of one stage. usage: wide.sh STAGE FROM TO STEP [AUTO]   -> captures/wide_STAGE.png
cd "$(dirname "$0")/.."; N=$1; [ $N = 1 ] || export SAVE=after$((N-1)); S=stage$N; [ $N = 1 ] && S=stage1_full; [ -n "$5" ] && export PR2_AUTO=5300; export PR2_BOT=1 BUILD=${BUILD:-build-pgo} PR2_WIDE=${W:-0.75} PR2_GFX=1,2,1,0,2; T=${T:-58} bash tools/seg.sh wd_$N$5 $S $2 $3 $4 4 4 | head -1
ASPECT=1.7778 python tools/view.py captures/wide_$N$5.png 380 5 0,0,1,1 captures/wd_$N$5/f*.bmp
