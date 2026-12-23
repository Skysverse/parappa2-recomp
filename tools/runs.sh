#!/bin/bash
# Two bounded runs at once: "a" captures a frame every SHOT fields, "b" traces. usage: runs.sh FIELDS_A SHOT FIELDS_B
cd "$(dirname "$0")/.."; R="$(pwd)"; ISO="$(ls "$R"/*.iso | head -1)"; mkdir -p captures/a captures/b; rm -f captures/{a,b}/f*.bmp
( cd captures/a; s=$(date +%s%N); PR2_HEADLESS=1 PR2_SHOT=$2 timeout 55 "$R/build/parappa2.exe" "$ISO" 0 $1 > out.txt 2>&1; echo "a exit $? in $(( ($(date +%s%N)-s)/1000000 )) ms, $(grep -E '^field' parappa2.log | tail -1)" ) &
( cd captures/b; PR2_HEADLESS=1 timeout 55 "$R/build/parappa2.exe" "$ISO" 1 $3 > out.txt 2>&1; echo "b exit $?, $(grep -E '^field' parappa2.log | tail -1)" ) & wait
python tools/sym.py captures/a/parappa2.log; ls captures/a/f*.bmp > /dev/null 2>&1 && python tools/sheet.py captures/a/sheet.png 4 4 captures/a/f*.bmp
grep -E '^\[game\]|^disc read|FATAL' captures/b/parappa2.log | grep -vE 'total|number of|_____|\^\^' | tail -${4:-14} | cut -c1-150
