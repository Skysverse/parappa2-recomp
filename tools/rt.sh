#!/bin/bash
# Real-time run in a window with quiet sound; logs frame timing. usage: rt.sh SECONDS [SKIP_FRAMES] [FAST_FORWARD_TO_FIELD]
cd "$(dirname "$0")/.."; R="$(pwd)"; ISO="$(ls "$R"/*.iso | head -1)"; export PATH="/c/Program Files/LLVM/bin:$PATH"
[ -n "$NOBUILD" ] || ninja -C build > build/log.txt 2>&1 || { grep -E 'error|undefined' build/log.txt | head; echo "BUILD FAILED"; exit 1; }
[ -f ${BUILD:-build}/config.ini ] && sed -i 's/^volume=.*/volume=12/' ${BUILD:-build}/config.ini
mkdir -p captures/rt; cd captures/rt; rm -f frametimes.csv presents.csv
[ -n "$SCRIPT" ] && export PR2_INPUT="$R/tests/$SCRIPT.txt"
SV="$R/captures/rt/saves-$(date +%s)-$$"; mkdir -p "$SV"; [ -n "$SAVE" ] && cp -r "$R/captures/fix/$SAVE/." "$SV/"; F=${3:-0}
[ $F -gt 30 ] && export PR2_NAV_UNTIL=$((F-30)) PR2_DRAW_FROM=$((F-30))
PR2_SAVES="$SV" PR2_FRAMELOG=1 PR2_FF=${3:-0} PR2_REST=${REST:-40} PR2_FIELDS=$(( ${3:-0} + $1*60 )) timeout $(($1+95)) "$R/${BUILD:-build}/parappa2.exe" "$ISO" > out.txt 2>&1; echo "exit $?"; cd "$R"; python tools/sym.py captures/rt/parappa2.log; grep -E 'presented|FATAL' captures/rt/parappa2.log; python tools/ft.py captures/rt/frametimes.csv ${2:-60}; [ -f captures/rt/presents.csv ] && [ "$(head -c 200 captures/rt/presents.csv | wc -l)" -gt 2 ] && grep monitor captures/rt/parappa2.log && python tools/pt.py captures/rt/presents.csv 2 $PTV
