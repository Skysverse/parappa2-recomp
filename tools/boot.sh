#!/bin/bash
# Short bounded headless runs, two at a time. usage: tools/boot.sh NAME VERBOSITY FIELDS [NAME VERBOSITY FIELDS]
R="$(cd "$(dirname "$0")/.." && pwd)"; ISO="$(ls "$R"/*.iso | head -1)"
while [ $# -ge 3 ]; do
  mkdir -p "$R/captures/$1"
  ( cd "$R/captures/$1" && PR2_HEADLESS=1 timeout 40 "$R/build/parappa2.exe" "$ISO" "$2" "$3" > out.txt 2>&1; echo "$1: exit $?, $(wc -l < out.txt) lines" ) &
  shift 3
done
wait
