#!/bin/bash
# Prove the fast rasteriser matches the scalar reference: same fields, both paths, side by side, byte-compared.
# usage: cmp.sh FIRST LAST STEP   (honours SCRIPT, SAVE and the PR2_ variables)
cd "$(dirname "$0")/.."; R="$(pwd)"; ISO="$(ls "$R"/*.iso | head -1)"; export PATH="/c/Program Files/LLVM/bin:$PATH"
ninja -C build > build/log.txt 2>&1 || { grep -E 'error|undefined' build/log.txt | head; echo "BUILD FAILED"; exit 1; }
one(){ mkdir -p captures/$1; rm -f captures/$1/*.bmp; ( cd captures/$1; s=$(date +%s%N); [ $1 = ref ] && export PR2_REF=1 PR2_THREADS=1; SV="saves-$(date +%s)-$$-$1"; mkdir -p "$SV"; [ -n "$SAVE" ] && cp -r "$R/captures/fix/$SAVE/." "$SV/"; [ -n "$SCRIPT" ] && export PR2_INPUT="$R/tests/$SCRIPT.txt"; PR2_SAVES="$SV" PR2_NAV_UNTIL=$(($2-60)) PR2_HEADLESS=1 PR2_SHOT=$4 PR2_SHOT_FROM=$2 PR2_DRAW_FROM=$(($2-3)) timeout ${T:-50} "$R/build/parappa2.exe" "$ISO" 0 $(($3+1)) > out.txt 2>&1; echo "$1: exit $? in $(( ($(date +%s%N)-s)/1000000 )) ms" ); }
one fast $1 $2 $3 & one ref $1 $2 $3 & wait
n=0; bad=0; for f in captures/ref/f*.bmp; do n=$((n+1)); cmp -s "$f" "captures/fast/$(basename $f)" || { bad=$((bad+1)); echo "differs: $(basename $f)"; }; done; echo "$n frames compared, $bad differ"
