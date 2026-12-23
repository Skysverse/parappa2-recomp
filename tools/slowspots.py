"""Where pictures were missed. usage: slowspots.py presents.csv [SECONDS_PER_ROW]   columns: time, game field, refreshes missed, cpu ms (median, max), wait ms (median), graphics card ms (mean), picture delay ms (mean)"""
import sys
r=[list(map(float,l.split(','))) for l in open(sys.argv[1]).read().split('\n')[1:] if l.count(',')==5]; w=float(sys.argv[2]) if len(sys.argv)>2 else 5
dt=[b[0]-a[0] for a,b in zip(r,r[1:])]; per=sorted(dt)[len(dt)//2]; rows={}
for a,b in zip(r,r[1:]): rows.setdefault(int(b[0]/1000//w),[]).append((max(0,round((b[0]-a[0])/per)-1),b))
for k,l in sorted(rows.items()):
    c=sorted(x[1][4] for x in l); q=sorted(x[1][5] for x in l); print(f'{k*w:6.0f} s  field {l[0][1][1]:7.0f}  missed {sum(x[0] for x in l):4d} of {round(w*1000/per)}  cpu {c[len(c)//2]:5.2f} {c[-1]:6.2f}  wait {q[len(q)//2]:5.2f}  card {sum(x[1][3] for x in l)/len(l)/1000:5.2f}  delay {sum(x[1][2] for x in l)/len(l)/1000:5.1f}')
