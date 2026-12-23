"""Summarise a frametimes.csv capture. usage: ft.py CSV [SKIP_FIRST_FRAMES]"""
import sys
r = [tuple(map(float, l.split(','))) for l in open(sys.argv[1]).read().split('\n')[1:] if l]
r = r[int(sys.argv[2]) if len(sys.argv) > 2 else 60:]
if not r: raise SystemExit('no frames')
w, g, a = (sorted(x[i] for x in r) for i in range(3)); n = len(r); q = lambda v, p: v[min(n - 1, int(n * p))]
print(f'{n} frames, average {1000 * n / sum(g):.3f} fps')
print(f'work ms     median {q(w,.5):.2f}  p95 {q(w,.95):.2f}  p99 {q(w,.99):.2f}  max {w[-1]:.2f}')
print(f'interval ms median {q(g,.5):.2f}  p95 {q(g,.95):.2f}  p99 {q(g,.99):.2f}  max {g[-1]:.2f}  over 20 ms: {sum(x > 20 for x in g)}')
print(f'audio queue samples min {a[0]:.0f} median {q(a,.5):.0f} max {a[-1]:.0f}')
