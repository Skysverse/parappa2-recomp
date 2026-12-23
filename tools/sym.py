"""Resolve +offsets from a CRASH report using the linker map. usage: sym.py LOG"""
import re, sys, bisect
syms = []
for l in open('build/parappa2.map', errors='replace'):
    m = re.match(r'\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})', l)
    if m: syms.append((int(m.group(2), 16) - 0x140000000, m.group(1)))
syms.sort(); keys = [s[0] for s in syms]
for l in open(sys.argv[1], errors='replace'):
    if l.startswith(('CRASH', 'guest ra', 'stack:', 'FATAL')):
        print(l.strip()[:300])
        if not l.startswith('FATAL'):
            for o in re.findall(r'\+([0-9a-f]+)', l):
                i = bisect.bisect_right(keys, int(o, 16)) - 1
                if i >= 0: print('   +' + o, syms[i][1][:90], '+%x' % (int(o, 16) - keys[i]))
