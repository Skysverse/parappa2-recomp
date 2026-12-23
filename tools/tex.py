"""Decode a texture from a vram.bin dump. usage: tex.py VRAM TEX0_HEX OUT.png"""
import re, sys, struct, zlib
src = open('runtime/gs.cpp').read()
def arr(n, src=src):
    m = re.search(r'static const u8 ' + n + r'\[\d+\]\[\d+\]=\{(.*?)\};', src, re.S); return [list(map(int, x.split(','))) for x in re.findall(r'\{([\d,]+)\}', m.group(1))]
b32, b16, b4, c8, c4 = arr('b32'), arr('b16'), arr('b4'), arr('c8'), arr('c4')
v = open(sys.argv[1], 'rb').read(); t = int(sys.argv[2], 16)
bp, bw, psm, w, h, cbp, cpsm, csa = t & 0x3fff, t >> 14 & 63, t >> 20 & 63, 1 << (t >> 26 & 15), 1 << (t >> 30 & 15), t >> 37 & 0x3fff, t >> 51 & 15, t >> 56 & 31
def c32(x, y): return (y >> 1) * 16 + [[0,1,4,5,8,9,12,13],[2,3,6,7,10,11,14,15]][y & 1][x]
def c16(x, y): return (y >> 1) * 32 + [[0,2,8,10,16,18,24,26,1,3,9,11,17,19,25,27],[4,6,12,14,20,22,28,30,5,7,13,15,21,23,29,31]][y & 1][x]
def p32(bp, bw, x, y): a = ((bp >> 5) + (y >> 5) * bw + (x >> 6)) * 2048 + ((bp & 31) << 6) + b32[(y & 31) // 8][(x & 63) // 8] * 64 + c32(x & 7, y & 7); return struct.unpack_from('<I', v, (a & 0xfffff) * 4)[0]
def p16(bp, bw, x, y): a = ((bp >> 5) + (y >> 6) * bw + (x >> 6)) * 4096 + ((bp & 31) << 7) + b16[(y & 63) // 8][(x & 63) // 16] * 128 + c16(x & 15, y & 7); return struct.unpack_from('<H', v, (a & 0x1fffff) * 2)[0]
def p8(bp, bw, x, y): cl = (y & 15) >> 2; a = ((bp >> 5) + (y >> 6) * (bw >> 1) + (x >> 7)) * 8192 + ((bp & 31) << 8) + b32[(y & 63) // 16][(x & 127) // 16] * 256 + cl * 64 + c8[y & 3][(x & 15) ^ (4 if cl & 1 else 0)]; return v[a & 0x3fffff]
def p4(bp, bw, x, y): cl = (y & 15) >> 2; a = ((bp >> 5) + (y >> 7) * (bw >> 1) + (x >> 7)) * 16384 + ((bp & 31) << 9) + b4[(y & 127) // 16][(x & 127) // 32] * 512 + cl * 128 + c4[y & 3][(x & 31) ^ (4 if cl & 1 else 0)]; return v[(a >> 1) & 0x3fffff] >> ((a & 1) * 4) & 15
print(f'bp {bp:x} bw {bw} psm {psm:x} {w}x{h} cbp {cbp:x} cpsm {cpsm} csa {csa}')
def pal(i):
    x, y = ((i & 7) | ((i & 16) >> 1), ((i & 8) >> 3) | (i >> 5 << 1)) if psm in (0x13, 0x1b) else (i & 7, i >> 3)
    if cpsm < 2: return p32(cbp, 1, x, y)
    c = p16(cbp, 1, x, y); return (c & 31) << 3 | (c >> 5 & 31) << 11 | (c >> 10 & 31) << 19 | (0x80000000 if c & 0x8000 else 0)
P = [pal(i) for i in range(256 if psm in (0x13, 0x1b) else 16)]
rows = []
for y in range(h):
    r = bytearray(b'\0')
    for x in range(w):
        c = P[p4(bp, bw, x, y)] if psm == 0x14 else P[p8(bp, bw, x, y)] if psm == 0x13 else p32(bp, bw, x, y)
        a = min(c >> 24, 128) / 128; k = 96 if (x ^ y) & 16 else 48
        r += bytes(int((c >> s & 255) * a + k * (1 - a)) for s in (0, 8, 16))
    rows.append(bytes(r))
ck = lambda n, b: struct.pack('>I', len(b)) + n + b + struct.pack('>I', zlib.crc32(n + b))
open(sys.argv[3], 'wb').write(b'\x89PNG\r\n\x1a\n' + ck(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ck(b'IDAT', zlib.compress(b''.join(rows))) + ck(b'IEND', b''))
