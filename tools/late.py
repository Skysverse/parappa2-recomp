"""Where late frames fall. usage: late.py frametimes.csv FIRST_FIELD"""
import sys
r=[tuple(map(float,l.split(','))) for l in open(sys.argv[1]).read().split('\n')[1:] if l.count(',')==2]; f0=int(sys.argv[2])
b=[(f0+i,x[0],x[2]) for i,x in enumerate(r) if i>=60 and x[1]>18]
print(len(b),'late:',' '.join(f'{f}:{w:.0f}ms/q{int(q)}' for f,w,q in b))
