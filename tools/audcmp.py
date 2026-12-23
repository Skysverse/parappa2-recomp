"""Check rendered music against the raw PCM on the disc: detects the track interleave, aligns the waveform, then checks every sample
for gaps, repeats and drift.  usage: audcmp.py audio.pcm DISC_FILE FILE_OFFSET START_SECOND SECONDS"""
import sys, array
a = array.array('h'); a.frombytes(open(sys.argv[1], 'rb').read()); out = (a[0::2], a[1::2])
off, s0, secs = int(sys.argv[3], 0), int(float(sys.argv[4]) * 48000), int(sys.argv[5])
f = open(sys.argv[2], 'rb'); f.seek(off); w = f.read(200 * 48000 * 2 * 4); B = 0x200
w = w[:len(w) // B * B]; s = array.array('h'); s.frombytes(w); nb = len(w) // B; best = []
for n in range(2, 25):                       # blocks of 256 samples; the right interleave makes tracks continuous
    d = e = 0
    for i in range(n * 40, min(nb - n, n * 40 + 4000)):
        d += abs(s[i * 256 + 255] - s[(i + n) * 256]); e += abs(s[i * 256 + 254] - s[i * 256 + 255])
    best.append((d / (e + 1), n))
best.sort(); print('interleave candidates', [(n, round(v, 2)) for v, n in best[:4]])
def check(n, t, ch):
    k = min(nb // n, (secs + s0 // 48000 + 5) * 188); ref = array.array('h')
    for i in range(k): ref.extend(s[(i * n + t) * 256:(i * n + t + 1) * 256])
    sg = bytes([x > 0 for x in ref]); L = out[ch]
    for p in range(s0, min(s0 + 48000 * secs, len(L) - 600), 9600):
        q = L[p:p + 400]
        if max(q) < 2500: continue
        for nudge in range(0, 200, 50):
            q = L[p + nudge:p + nudge + 200]; j = sg.find(bytes([x > 0 for x in q]))
            if j < 0: continue
            y = ref[j:j + 200]; r = sum(u * v for u, v in zip(q, y)) / (sum(v * v for v in y) or 1)
            if not 0.1 < r < 1.6 or max(abs(u - v * r) for u, v in zip(q, y)) > 300: continue
            p += nudge; o = j - p; end = min(s0 + 48000 * secs, len(L), len(ref) - o); er = [abs(u - v * r) for u, v in zip(L[p:end], ref[p + o:end + o])]; bad = [i for i, v in enumerate(er) if v > 60]
            print(f'interleave {n} track {t} -> output channel {ch}: output {p / 48000:.2f} s = stream {j / 48000:.2f} s, volume {r:.3f}; {len(er) / 48000:.1f} s compared, {len(bad)} samples off by more than 60, worst {max(er):.0f}' + (f', first {(p + bad[0]) / 48000:.3f} s' if bad else '')); return True
    return False
for v, n in best[:2]:
    hit = [t for t in range(n) if check(n, t, 0)]
    if hit:
        for t in range(n):
            if t not in hit: check(n, t, 1)
        break
else: print('no alignment found')
