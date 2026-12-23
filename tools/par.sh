#!/bin/bash
# Same frame under different PR2_DBG switches, side by side (max 3 at once). usage: par.sh FIELD DBG [DBG] [DBG]
cd "$(dirname "$0")/.."; R="$(pwd)"; ISO="$(ls "$R"/*.iso | head -1)"; export PATH="/c/Program Files/LLVM/bin:$PATH"
ninja -C build > build/log.txt 2>&1 || { grep -E 'error|undefined' build/log.txt | head; echo "BUILD FAILED"; exit 1; }
F=$1; shift; fs=()
for d in "$@"; do mkdir -p captures/p$d; rm -f captures/p$d/*.bmp; fs+=("captures/p$d/f$(printf %05d $F).bmp"); ( cd captures/p$d; PR2_HEADLESS=1 PR2_DBG=$d PR2_SHOT=$F PR2_SHOT_FROM=$F PR2_DRAW_FROM=$((F-3)) timeout ${T:-20} "$R/build/parappa2.exe" "$ISO" 0 $((F+1)) > out.txt 2>&1; echo "dbg $d exit $?" ) & done; wait
python tools/sheet.py captures/par.png ${DIV:-1} ${COLS:-2} "${fs[@]}"
