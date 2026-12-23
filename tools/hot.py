"""Hot functions from samples.txt and the linker map. usage: hot.py SAMPLES [MAP] [N]"""
import re, sys, bisect, collections
syms = sorted((int(m.group(2), 16) - 0x140000000, m.group(1)) for m in (re.match(r'\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})', l) for l in open(sys.argv[2] if len(sys.argv) > 2 else 'build/parappa2.map', errors='replace')) if m)
k = [s[0] for s in syms]; c = collections.Counter(); n = 0
for l in open(sys.argv[1]):
    x = int(l, 16); n += 1; i = bisect.bisect_right(k, x) - 1; c[syms[i][1] if 0 <= i and x < 0x4000000 else 'system'] += 1
print(n, 'samples')
for s, v in c.most_common(int(sys.argv[3]) if len(sys.argv) > 3 else 28): print(f'{100 * v / n:5.1f}%  {s[:90]}')
