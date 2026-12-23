#!/bin/bash
# Reach the attract movie quickly (test poke of the loop counter). usage: movie.sh LAST_FIELD [LOGLEVEL]
cd "$(dirname "$0")/.."; R="$(pwd)"; mkdir -p captures/mv/saves; cd captures/mv
PR2_IPULOG=1 PR2_POKE=380018:1 PR2_HEADLESS=1 PR2_SAVES=saves PR2_INPUT="$R/tests/title.txt" PR2_DRAW_FROM=99999 timeout ${T:-60} "$R/build/parappa2.exe" "$(ls "$R"/*.iso)" ${2:-1} $1 > /dev/null 2>&1; echo "exit $?"
