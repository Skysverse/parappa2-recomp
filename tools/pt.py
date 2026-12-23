"""Smoothness at the monitor's rate, from presents.csv. usage: pt.py presents.csv [SKIP_SECONDS]
A perfectly smooth run shows a new picture at every refresh, and the game moves on by the same amount each time."""
import sys
r=[list(map(float,l.split(','))) for l in open(sys.argv[1]).read().split('\n')[1:] if l.count(',')==5]; sk=float(sys.argv[2]) if len(sys.argv)>2 else 2
r=[x for x in r if x[0]>=r[0][0]+sk*1000]; n=len(r); T=(r[-1][0]-r[0][0])/1000; rf=r[-1][3]-r[0][3]; pc=r[-1][2]-r[0][2]
st=[b[1]-a[1] for a,b in zip(r,r[1:])]; dt=[b[0]-a[0] for a,b in zip(r,r[1:])]; per=sorted(dt)[len(dt)//2]; ideal=(r[-1][1]-r[0][1])/T*per/1000
miss=sum(max(0,round(d/per)-1) for d in dt); odd=sum(1 for s,d in zip(st,dt) if abs(s-ideal*round(d/per))>0.12); cpu=sorted(x[4] for x in r)
print(f'{n} pictures in {T:.1f} s = {n/T:.2f} fps; refresh every {per:.3f} ms; refreshes missed {miss}; game speed {(r[-1][1]-r[0][1])/T:.3f} fields/s; uneven steps {odd}; cpu ms median {cpu[n//2]:.2f} p95 {cpu[int(n*.95)]:.2f} p99 {cpu[int(n*.99)]:.2f} max {cpu[-1]:.2f}')
if '-v' in sys.argv:
    for a,b in zip(r,r[1:]):
        if round((b[0]-a[0])/per)>1 or abs(b[1]-a[1]-ideal*round((b[0]-a[0])/per))>0.12: print(f'  at {b[0]/1000:.2f} s field {b[1]:.2f}: step {b[1]-a[1]:.2f}, {(b[0]-a[0])/per:.0f} refreshes, cpu {b[4]:.1f}')
