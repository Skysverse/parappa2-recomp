"""Contact sheet from 32-bit BMP captures. usage: sheet.py OUT.png SCALE_DIV COLS file.bmp ..."""
import sys, struct, zlib
def rd(p):
    d = open(p, 'rb').read(); w, h = struct.unpack('<ii', d[18:26]); h = abs(h); return w, h, d[54:]
out, div, cols, fs = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4:]
import os
fs = [f for f in fs if os.path.exists(f)]
if not fs: raise SystemExit('no captures')
im = [rd(f) for f in fs]; w = max(i[0] for i in im) // div; h = max(i[1] for i in im) // div; rows = -(-len(im) // cols)
W, H = w * cols, h * rows; buf = bytearray(W * H * 3)
for n, (iw, ih, d) in enumerate(im):
    ox, oy = n % cols * w, n // cols * h
    for y in range(ih // div):
        row = d[y * div * iw * 4:(y * div + 1) * iw * 4]; o = ((oy + y) * W + ox) * 3
        k = iw // div
        buf[o:o + k * 3:3] = row[2::4 * div][:k]; buf[o + 1:o + 1 + k * 3:3] = row[1::4 * div][:k]; buf[o + 2:o + 2 + k * 3:3] = row[0::4 * div][:k]
raw = b''.join(b'\0' + bytes(buf[y * W * 3:(y + 1) * W * 3]) for y in range(H))
ck = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open(out, 'wb').write(b'\x89PNG\r\n\x1a\n' + ck(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + ck(b'IDAT', zlib.compress(raw, 6)) + ck(b'IEND', b''))
