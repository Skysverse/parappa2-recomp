#!/bin/bash
# Record the execution profile used by the release build: instrumented build, headless training runs, merge into tools/parappa2.profdata.
cd "$(dirname "$0")/.."; R="$(pwd)"; export PATH="/c/Program Files/LLVM/bin:$PATH"; mkdir -p captures/prof
cmake -G Ninja -B build-gen -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DPR2_PROFILE=GEN > /dev/null && ninja -C build-gen 2>&1 | grep -E 'error|FAILED|^\[.*Linking' ; export BUILD=build-gen FULL=1 PR2_BOT=1
t(){ LLVM_PROFILE_FILE="$R/captures/prof/$1.profraw" SAVE=$2 T=${T:-280} bash tools/seg.sh p_$1 $3 $4 $5 100000 2 2 | head -1; }
t open "" - 900 2600 & t cut2 after1 stage2 5100 7000 & wait
t cut8 after7 stage8 5700 7000 & t song1 "" stage1_full 8400 10500 & wait
PR2_AUTO=5300 t song4 after3 stage4 12000 13500 & PR2_AUTO=5300 t song8 after7 stage8 8000 9500 & wait
export PR2_GFX=1,1,1,1,0 PR2_ALPHA=0.5     # the recorded-field path with in-between pictures
t gcut3 after2 stage3 5700 6500 & PR2_AUTO=5300 t gsong4 after3 stage4 12000 12900 & wait
t gopen "" - 1000 1800 & t gcut6 after5 stage6 6500 7200 & wait
llvm-profdata merge -output=tools/parappa2.profdata captures/prof/*.profraw && ls -la tools/parappa2.profdata
