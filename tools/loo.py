"""Summary of loo.txt files: how well skipped fields are rebuilt. usage: loo.py loo.txt..."""
import sys,re
for p in sys.argv[1:]:
    A=[];W=[];cuts=0
    for l in open(p):
        t=l.split()
        if len(t)>3 and t[1]=='avg': A.append(float(t[2])); W.append((float(t[4]),int(t[0]),t[6]))
        elif len(t)>1 and t[1]=='cut': cuts+=1
    if not A: print(p,'empty'); continue
    a=sorted(A); W.sort(reverse=True); print(f'{p}: {len(A)} fields, {cuts} cuts; average error {sum(A)/len(A):.2f} (p95 {a[int(len(a)*.95)]:.2f}); worst block '+', '.join(f'{w:.0f}@{f}[{b}]' for w,f,b in W[:8]))
