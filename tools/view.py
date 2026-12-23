"""Side-by-side crops at screen size. usage: view.py OUT.png CELL_W COLS X0,Y0,X1,Y1 file.bmp...   (region in 0..1; pictures are shown stretched to 4:3 with averaging)"""
import sys,struct,zlib
out,cw,cols=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); x0,y0,x1,y1=map(float,sys.argv[4].split(',')); fs=sys.argv[5:]
import os; ASPECT=float(os.environ.get('ASPECT','1.3333')); ch=int(cw*(y1-y0)/(x1-x0)/ASPECT); rows=-(-len(fs)//cols); W,H=cw*cols,ch*rows; buf=bytearray(W*H*3)
for n,f in enumerate(fs):
    d=open(f,'rb').read(); w,h=struct.unpack('<ii',d[18:26]); h=abs(h); ox,oy=n%cols*cw,n//cols*ch
    xs=[]; 
    for i in range(cw):
        a=(x0+(x1-x0)*i/cw)*w; b=(x0+(x1-x0)*(i+1)/cw)*w; xs.append((int(a),max(int(a)+1,int(b+.5))))
    for j in range(ch):
        a=(y0+(y1-y0)*j/ch)*h; b=(y0+(y1-y0)*(j+1)/ch)*h; ys=range(int(a),min(h,max(int(a)+1,int(b+.5)))); R=[d[54+y*w*4:54+(y+1)*w*4] for y in ys]; o=((oy+j)*W+ox)*3
        for i,(p,q) in enumerate(xs):
            q=min(q,w); c=len(R)*(q-p)
            for k in range(3): buf[o+i*3+k]=sum(sum(r[p*4+2-k:q*4:4]) for r in R)//c
raw=b''.join(b'\0'+bytes(buf[y*W*3:(y+1)*W*3]) for y in range(H)); ck=lambda t,b: struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
open(out,'wb').write(b'\x89PNG\r\n\x1a\n'+ck(b'IHDR',struct.pack('>IIBBBBB',W,H,8,2,0,0,0))+ck(b'IDAT',zlib.compress(raw,6))+ck(b'IEND',b''))
