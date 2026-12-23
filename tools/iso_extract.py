"""Read-only ISO9660 extractor. usage: iso_extract.py ISO OUTDIR [prefix ...]"""
import sys, struct, os

def entries(f):
    def rd(lba, n):
        f.seek(lba * 2048)
        return f.read(n)
    pvd = rd(16, 2048)
    if pvd[1:6] != b'CD001':
        raise SystemExit('not an ISO9660 image')
    def walk(lba, size, path):
        d = rd(lba, size)
        i = 0
        while i < size:
            r = d[i]
            if r == 0:
                i = (i // 2048 + 1) * 2048
                continue
            e = d[i:i + r]
            i += r
            l, = struct.unpack('<I', e[2:6])
            s, = struct.unpack('<I', e[10:14])
            name = e[33:33 + e[32]]
            if name in (b'\0', b'\1'):
                continue
            name = name.decode('latin1').split(';')[0]
            if e[25] & 2:
                yield from walk(l, s, path + name + '/')
            else:
                yield path + name, l, s
    r = pvd[156:190]
    yield from walk(struct.unpack('<I', r[2:6])[0], struct.unpack('<I', r[10:14])[0], '')

if __name__ == '__main__':
    iso, out, pre = sys.argv[1], sys.argv[2], tuple(sys.argv[3:])
    with open(iso, 'rb') as f:
        for path, lba, size in list(entries(f)):
            if pre and not path.startswith(pre):
                continue
            dst = os.path.join(out, path)
            os.makedirs(os.path.dirname(dst) or '.', exist_ok=True)
            f.seek(lba * 2048)
            with open(dst, 'wb') as o:
                left = size
                while left:
                    b = f.read(min(left, 1 << 22))
                    if not b:
                        raise SystemExit('truncated ISO at ' + path)
                    o.write(b)
                    left -= len(b)
            print(size, path)
