"""usage: admachk.py DIR DISC_FILE  - music blocks: disc -> driver -> sound chip -> output"""
import sys, struct, array
d = open(sys.argv[1] + '/adma.pcm', 'rb').read(); n = len(d) // 1028; T = [struct.unpack_from('<I', d, i * 1028)[0] for i in range(n)]; blk = [d[i * 1028 + 4:(i + 1) * 1028] for i in range(n)]
disc = open(sys.argv[2], 'rb').read(); gaps = [T[i + 1] - T[i] for i in range(n - 1)]
print(n, 'blocks; spacing in samples:', {g: gaps.count(g) for g in sorted(set(gaps))[:8]})
run = 0; pos = -1; bad = 0; jumps = []; stride = 0; matched = 0
for i, b in enumerate(blk):
    if not any(b): pos = -1; continue
    if pos >= 0 and stride and disc[pos + stride:pos + stride + 512] == b[:512]: pos += stride; matched += 1; continue
    p = disc.find(b[:512], pos + 1 if pos >= 0 else 0)
    if p < 0: bad += 1; continue
    if pos >= 0: jumps.append((i, round(T[i] / 48000, 2), p - pos)); stride = p - pos
    pos = p; matched += 1
print('blocks found on the disc:', matched, 'not found:', bad, 'position changes:', jumps[:12])
a = array.array('h'); a.frombytes(open(sys.argv[1] + '/audio.pcm', 'rb').read())
for i in (n // 3, n // 2, n * 3 // 4):
    x = array.array('h'); x.frombytes(blk[i][:512])
    if max(map(abs, x)) < 500: continue
    for lag in range(0, 1024):
        y = a[(T[i] + lag) * 2:(T[i] + lag + 256) * 2:2]; r = sum(u * v for u, v in zip(x, y)) / (sum(u * u for u in x) or 1)
        if abs(r) > .05 and sum((v - r * u) ** 2 for u, v in zip(x, y)) < .02 * sum(v * v for v in y): print(f'block {i}: appears in the output {lag} samples later at volume {r:.3f}'); break
    else: print(f'block {i}: not found in the output')
