#!/bin/bash
# One bounded headless segment with its own folder and sheet. FULL=1 draws every field; the default draws only just before each capture.
# usage: seg.sh NAME SCRIPT|- FROM TO STEP [DIV] [COLS]
cd "$(dirname "$0")/.."; R="$(pwd)"; ISO="$(ls "$R"/*.iso | head -1)"; D="captures/$1"; mkdir -p "$D"; rm -f "$D"/f*.bmp; cd "$D"
SV="$R/$D/saves-$(date +%s)-$$"; mkdir -p "$SV"   # every run gets its own new card folder; nothing is ever deleted
[ -n "$SAVE" ] && cp -r "$R/captures/fix/$SAVE/." "$SV/"   # start from a saved game
[ "$2" != - ] && export PR2_INPUT="$R/tests/$2.txt"; s=$(date +%s%N)
[ "$FULL" = 2 ] && export PR2_DRAW_FROM_X=1
[ -z "$FULL" ] && export PR2_DRAW_NEAR=$5
PR2_HEADLESS=1 PR2_SAVES="$SV" PR2_SHOT=$5 PR2_SHOT_FROM=$3 PR2_DRAW_FROM=$(($3-3)) timeout ${T:-45} "$R/${BUILD:-build}/parappa2.exe" "$ISO" 1 $(($4+1)) > out.txt 2>&1
echo "$1: exit $? in $(( ($(date +%s%N)-s)/1000000 )) ms, $(grep -E '^field' parappa2.log | tail -1)"; cd "$R"; python tools/sym.py "$D/parappa2.log"; python tools/sheet.py "$D/sheet.png" ${6:-4} ${7:-4} "$D"/f*.bmp
