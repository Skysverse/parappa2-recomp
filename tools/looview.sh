#!/bin/bash
# Sheet of the worst rebuilt fields. usage: looview.sh OUT.png N DIR...   (pairs: real, rebuilt)
cd "$(dirname "$0")/.."; O=$1 N=$2; shift 2; python - $N "$@" <<'PY' | tr -d '\r' > captures/looview.txt
import sys,os
n=int(sys.argv[1])
for d in sys.argv[2:]:
    w=[]
    for l in open(d+'/loo.txt'):
        t=l.split()
        if len(t)>4 and t[1]=='avg' and os.path.exists(f'{d}/r{int(t[0]):05d}.bmp'): w.append((float(t[4]),int(t[0])))
    w.sort(reverse=True)
    for _,f in w[:n]: print(f'{d}/r{f:05d}.bmp {d}/b{f:05d}.bmp')
PY
grep -o 'r0[0-9]*' captures/looview.txt | tr '\n' ' '; python tools/view.py $O 320 6 0,0,1,1 $(cat captures/looview.txt)
