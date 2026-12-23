"""Difference between two pictures or two sets. usage: picdiff.py DIR_A DIR_B SHIFT [OUT_DIR]   compares A/fN with B/f(N+SHIFT); writes side-by-side sheets"""
import struct,sys,glob,os
def rd(p):
    d=open(p,'rb').read(); w,h=struct.unpack('<ii',d[18:26]); return w,abs(h),d[54:]
A,B,s=sys.argv[1],sys.argv[2],int(sys.argv[3])
for p in sorted(glob.glob(A+'/f*.bmp')):
    n=int(os.path.basename(p)[1:6]); q=f'{B}/f{n+s:05d}.bmp'
    if not os.path.exists(q): continue
    w,h,a=rd(p); w2,h2,b=rd(q)
    if (w,h)!=(w2,h2): print(n,'sizes differ'); continue
    a=a[0::4]+a[1::4]+a[2::4]; b=b[0::4]+b[1::4]+b[2::4]; t=0; big=0; m=0; c=0
    for x,y in zip(a[::7],b[::7]):
        d=abs(x-y); t+=d; c+=1; big+=d>8; m=max(m,d)
    print(f'field {n}: mean {t/c:.3f}  over 8: {100*big/c:.2f} %  max {m}')
