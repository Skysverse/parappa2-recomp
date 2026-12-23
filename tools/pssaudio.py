"""Compare recorded output with the PCM track of the MPEG movie. usage: pssaudio.py audio.pcm ISO SECTOR NSECTORS START_SECOND"""
import sys,array,math
pcm,iso,lsn,ns,t0=sys.argv[1],sys.argv[2],int(sys.argv[3]),int(sys.argv[4]),float(sys.argv[5])
with open(iso,'rb') as f: f.seek(lsn*2048); d=f.read(ns*2048)
raw=bytearray(); p=0
while True:
    p=d.find(b'\x00\x00\x01\xbd',p)
    if p<0: break
    l=d[p+4]<<8|d[p+5]; h=d[p+8]; raw+=d[p+9+h+4:p+6+l]; p+=6+l
raw=raw[40:]; L=bytearray(); 
for i in range(0,len(raw)-1023,1024): L+=raw[i:i+512]
src=array.array('h'); src.frombytes(bytes(L[:len(L)&~1])); print('movie track: %.1f s'%(len(src)/48000))
o=array.array('h'); o.frombytes(open(pcm,'rb').read()); o=o[0::2]
def best(at,lo,hi,n=600):
    a=o[at:at+n]; ea=math.sqrt(sum(x*x for x in a)) or 1; b=(-2,0)
    for s in range(max(lo,0),hi):
        c=src[s:s+n:1]
        if len(c)<n: break
        q=sum(x*y for x,y in zip(a[::12],c[::12])); e=math.sqrt(sum(x*x for x in a[::12])*sum(y*y for y in c[::12])) or 1
        if q/e>b[0]: b=(q/e,s)
    return b
off=None
for k in range(0,250,18):
    at=int((t0+3+k)*48000); 
    if at+600>len(o): break
    c=(at-off) if off is not None else int(3*48000); w=2500 if off is not None else 150000
    r=best(at,c-w,c+w)
    if off is None and r[0]>.98: off=at-r[1]
    print(f'output {at/48000:7.2f} s -> track {r[1]/48000:7.3f} s  match {r[0]:.3f}  offset {(at-r[1]) if r[0]>.98 else None}')
