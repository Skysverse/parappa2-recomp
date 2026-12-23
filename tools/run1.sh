#!/bin/bash
# Build, then one bounded run that both traces and captures. usage: run1.sh FIELDS SHOT_EVERY [FIRST_SHOT] [TRACE_LINES]
cd "$(dirname "$0")/.."; R="$(pwd)"; ISO="$(ls "$R"/*.iso | head -1)"; export PATH="/c/Program Files/LLVM/bin:$PATH"
if ! ninja -C build > build/log.txt 2>&1; then grep -E 'error|undefined' build/log.txt | head -20; echo "BUILD FAILED, nothing was run"; exit 1; fi
mkdir -p captures/a; rm -f captures/a/f*.bmp; cd captures/a; s=$(date +%s%N)
PR2_SAVES="$R/captures/a/saves" PR2_HEADLESS=1 PR2_SHOT=$2 PR2_SHOT_FROM=${3:-0} PR2_DRAW_FROM=$(( ${3:-0} > 3 ? ${3:-0} - 3 : 0 )) timeout ${T:-55} "$R/build/parappa2.exe" "$ISO" 1 $1 > out.txt 2>&1; echo "exit $? in $(( ($(date +%s%N)-s)/1000000 )) ms, $(grep -E '^field' parappa2.log | tail -1), $(grep 'gs prims' parappa2.log | tail -1)"
cd "$R"; python tools/sym.py captures/a/parappa2.log; ls captures/a/f*.bmp > /dev/null 2>&1 && python tools/sheet.py captures/a/sheet.png ${DIV:-4} 4 captures/a/f*.bmp
grep -E '^\[game\]|^disc read|FATAL|^\[watch' captures/a/parappa2.log | grep -vE 'total|number of|_____|\^\^' | tail -${4:-14} | cut -c1-150
