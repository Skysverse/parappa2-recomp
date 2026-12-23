"""Stretches where the game thread was slow. usage: slowgame.py frametimes.csv [FIRST_FIELD]   running: time the thread really ran; faults: memory pages fetched"""
import sys
r=[list(map(float,l.split(','))) for l in open(sys.argv[1]).read().split('\n')[1:] if l.count(',')==4]; o=int(sys.argv[2]) if len(sys.argv)>2 else 4700
for i in range(0,len(r),300):
    b=r[i:i+300]; w=sorted(x[0] for x in b); s=[x for x in b if x[0]>16.7]
    if len(s)>3 or '-a' in sys.argv: q=sorted(x[3] for x in b); print(f'field ~{o+i}: over 16.7 ms {len(s)}, work median {w[len(w)//2]:.1f} p95 {w[int(len(w)*.95)]:.1f}, running median {q[len(q)//2]:.1f} p95 {q[int(len(q)*.95)]:.1f}, faults/field {sum(x[4] for x in b)/len(b):.0f} max {max(x[4] for x in b):.0f}, sound queue min {min(x[2] for x in b):.0f}')
