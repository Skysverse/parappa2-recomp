#!/bin/bash
# Compare the current build with frames saved from an earlier one. usage: same.sh save|check NAME FIRST LAST STEP   (honours SCRIPT, SAVE, PR2_BOT)
cd "$(dirname "$0")/.."; R="$(pwd)"; ISO="$(ls "$R"/*.iso | head -1)"; export PATH="/c/Program Files/LLVM/bin:$PATH"
[ "$1" = check ] && [ -z "$BUILD" ] && { ninja -C build > build/log.txt 2>&1 || { grep -E 'error|undefined' build/log.txt | head; echo "BUILD FAILED, nothing compared"; exit 1; }; }
D="captures/same/$2-$1"; mkdir -p "$D"; SV="$R/$D/saves-$(date +%s)-$$"; mkdir -p "$SV"; [ -n "$SAVE" ] && cp -r "$R/captures/fix/$SAVE/." "$SV/"; [ -n "$SCRIPT" ] && export PR2_INPUT="$R/tests/$SCRIPT.txt"
( cd "$D"; PR2_HEADLESS=1 PR2_SAVES="$SV" PR2_NAV_UNTIL=$(($3-60)) PR2_SHOT=$5 PR2_SHOT_FROM=$3 PR2_DRAW_FROM=$(($3-6)) timeout ${T:-50} "$R/${BUILD:-build}/parappa2.exe" "$ISO" 0 $(($4+1)) > out.txt 2>&1 ); echo "$1 $2: exit $?"
if [ "$1" = check ]; then n=0; b=0; for f in captures/same/$2-save/f*.bmp; do g="captures/same/$2-check/$(basename "$f")"; [ "$g" -nt ${BUILD:-build}/parappa2.exe ] || { echo "stale $g"; b=$((b+1)); }; n=$((n+1)); cmp -s "$f" "$g" || { b=$((b+1)); echo "differs $(basename "$f")"; }; done; echo "$2: $n frames, $b problems"; fi
