"""Vertical offset between consecutive fields on still parts of a scene. usage: fieldoff.py DIR N   (needs fN..fN+3.bmp)
Only pixels that are equal two fields apart in both parities are compared, so moving parts are ignored."""
import struct,sys
def rd(p):
    d=open(p,'rb').read(); w,h=struct.unpack('<ii',d[18:26]); return w,[d[54+y*2*w*4+1:54+(y*2+1)*w*4:4] for y in range(-h//2)]
D,n=sys.argv[1],int(sys.argv[2]); g=[rd(f'{D}/f{n+i:05d}.bmp') for i in range(4)]; w=g[0][0]; f=[x[1] for x in g]; H=len(f[0])
S=(-1,-.5,0,.5,1); e=dict.fromkeys(S,0.0); c=0
for y in range(4,H-4):
    for x in range(0,w,2):
        if abs(f[0][y+1][x]-f[0][y-1][x])<=16: continue
        if any(f[0][y+k][x]!=f[2][y+k][x] or f[1][y+k][x]!=f[3][y+k][x] for k in(-1,0,1)): continue
        c+=1; a=f[0][y][x]; b=[f[1][y+k][x] for k in(-1,0,1)]
        for s,v in zip(S,(b[0],(b[0]+b[1])/2,b[1],(b[1]+b[2])/2,b[2])): e[s]+=abs(a-v)
print(f'{D} field {n} flag {n&1}: {c} px, error by shift',{s:round(v/max(c,1),2) for s,v in e.items()})
