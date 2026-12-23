"""One line per stage from captures/rt/pr_N.csv. usage: ptall.py [SKIP_SECONDS] [DIR]   Skips the fast-forward at the start."""
import sys,os
sk=float(sys.argv[1]) if len(sys.argv)>1 else 6; D=sys.argv[2] if len(sys.argv)>2 else 'captures/rt'
for n in range(1,9):
    p=f'{D}/pr_{n}.csv'
    if not os.path.exists(p): continue
    r=[list(map(float,l.split(','))) for l in open(p).read().split('\n')[1:] if l.count(',')==5]
    # start of normal speed: first point after which 2 s of game take 2 s
    i=0
    while i+240<len(r) and abs((r[i+240][1]-r[i][1])/((r[i+240][0]-r[i][0])/1000)-59.94)>1.5: i+=20
    r=[x for x in r if x[0]>=r[i][0]+sk*1000]; T=(r[-1][0]-r[0][0])/1000; dt=[b[0]-a[0] for a,b in zip(r,r[1:])]; per=sorted(dt)[len(dt)//2]
    miss=[max(0,round(d/per)-1) for d in dt]; v=59.94*per/1000; odd=sum(1 for a,b,d in zip(r,r[1:],dt) if abs((b[1]-a[1])-v*round(d/per))>0.25); de=sorted(x[2]/1000 for x in r); run=0; worst=0
    for a,m in zip(r,miss): worst=max(worst,m)
    print(f'stage {n}: {len(r)/T:6.2f} pictures/s, missed {sum(miss):4d} of {round(T*1000/per)} ({100*sum(miss)*per/T/1000:.2f} %), longest gap {worst+1} refreshes, uneven steps {odd}, delay ms median {de[len(de)//2]:.1f} p95 {de[int(len(de)*.95)]:.1f}, game {(r[-1][1]-r[0][1])/T:.3f} fields/s')
