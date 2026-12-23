#!/bin/bash
# Build, then (only if the build succeeded) run bounded boots in parallel. Same arguments as boot.sh.
cd "$(dirname "$0")/.."; export PATH="/c/Program Files/LLVM/bin:$PATH"
[ -f build/build.ninja ] || cmake -G Ninja -B build -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release > /dev/null || exit 1
if ! ninja -C build > build/log.txt 2>&1; then grep -E 'error|undefined' build/log.txt | head -20; echo "BUILD FAILED, nothing was run"; exit 1; fi
args=("$@"); while [ $# -ge 3 ]; do rm -f "captures/$1"/f*.bmp; shift 3; done
bash tools/boot.sh "${args[@]}"
