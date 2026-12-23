#!/bin/bash
# Real-time run in a window with quiet sound; logs frame timing. usage: rt.sh SECONDS [SKIP_FRAMES] [FAST_FORWARD_TO_FIELD]
cd "$(dirname "$0")/.."; R="$(pwd)"; ISO="$(ls "$R"/*.iso | head -1)"; export PATH="/c/Program Files/LLVM/bin:$PATH"
ninja -C build > build/log.txt 2>&1 || { grep -E 'error|undefined' build/log.txt | head; echo "BUILD FAILED"; exit 1; }
[ -f build/config.ini ] && sed -i 's/^volume=.*/volume=12/' build/config.ini
mkdir -p captures/rt; cd captures/rt; rm -f frametimes.csv
PR2_FRAMELOG=1 PR2_FF=${3:-0} PR2_FIELDS=$(( ${3:-0} + $1*60 )) timeout $(($1+20)) "$R/build/parappa2.exe" "$ISO" > out.txt 2>&1; echo "exit $?"; cd "$R"; python tools/sym.py captures/rt/parappa2.log; grep -E 'presented|FATAL' captures/rt/parappa2.log; python tools/ft.py captures/rt/frametimes.csv ${2:-60}
