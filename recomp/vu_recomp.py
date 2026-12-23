"""Static recompiler for the game's single VU1 microprogram -> C++.  usage: vu_recomp.py EXTRACTED_DIR OUTPUT_DIR
Flag, Q and P results become visible after their hardware latency, tracked with a cycle counter; register results are interlocked on hardware."""
import sys, os
from vu import program, upper, lower
P = program(open(os.path.join(sys.argv[1], 'SCUS_971.67'), 'rb').read())
N = max(P) + 1
U, L = [upper(P[a][1]) for a in range(N)], [lower(P[a][0]) for a in range(N)]
for a in range(N):
    if U[a]['I']: L[a] = dict(op='loi')
    if U[a]['op'] is None or L[a]['op'] is None: raise SystemExit(f'VU1 {a:#x}: undecodable {P[a][0]:08x} {P[a][1]:08x}')
BRANCH = {'b','bal','jr','jalr','ibeq','ibne','ibltz','ibgtz','iblez','ibgez'}
tgt = lambda a: a + 1 + L[a]['imm11']
FMAC = {'add','sub','mul','madd','msub','adda','suba','mula','madda','msuba','opmula','opmsub'}
def succ(a):          # successors in execution order, treating delay slots as part of their branch
    if a > 0 and L[a - 1]['op'] in BRANCH:
        o = L[a - 1]['op']; r = []
        if o in ('b', 'bal'): r = [tgt(a - 1)]
        elif o in ('jr', 'jalr'): r = [x + 2 for x in range(N) if L[x]['op'] == 'bal']
        else: r = [tgt(a - 1), a + 1]
        return [x for x in r if x < N]
    if a > 0 and U[a - 1]['E']: return []
    return [a + 1] if a + 1 < N else []
need = set()          # FMAC instructions whose MAC flags can reach an FMAND
for a in range(N):
    if U[a]['op'] not in FMAC: continue
    seen, st = set(), [(s, 1) for s in succ(a)]
    while st:
        x, d = st.pop()
        if (x, d) in seen or d > 14: continue
        seen.add((x, d))
        if L[x]['op'] == 'fmand': need.add(a); break
        st += [(s, d + 1) for s in succ(x)]
labels = {0} | {a + 2 for a in range(N) if U[a]['E'] and a + 2 < N}
for a in range(N):
    if L[a]['op'] in BRANCH and L[a]['op'] not in ('jr', 'jalr'): labels.add(tgt(a))
    if L[a]['op'] == 'bal': labels.add(a + 2)
ret = sorted({a + 2 for a in range(N) if L[a]['op'] == 'bal'})
entries = sorted({0} | {a + 2 for a in range(N) if U[a]['E'] and a + 2 < N} | set(ret))
# Entry points are chosen by the game's VIF packets: accept every branch target and every address nothing falls through into.
free = {a + 2 for a in range(N) if L[a]['op'] in ('b', 'jr', 'jalr') and a + 2 < N}
labels |= free; entries = sorted(set(entries) | free | {x for x in labels if x < N})
mask = lambda d: (d >> 3 & 1) | (d >> 1 & 2) | (d << 1 & 4) | (d << 3 & 8)
vf, vi = (lambda r: f'vf{r}'), (lambda r: f'vi{r}')
def vfr(o):           # VF registers read, for stall estimates
    return set()
def writes_vi(l):
    o = l['op']
    if o in ('iadd','isub','iand','ior'): return l['fd'] & 15
    if o in ('iaddi','iaddiu','isubiu','mtir','fmand','fcget','xtop','xitop','ilw','ilwr'): return l['ft'] & 15
    if o in ('lqi','lqd'): return l['fs'] & 15
    if o in ('sqi','sqd'): return l['ft'] & 15
    if o in ('fcand','fcor'): return 1
    if o == 'bal': return l['ft'] & 15
    return 0
# VF registers known to hold finite values at this point: complete results of arithmetic. Reset at every label.
clean = set()
def track(a):
    if a in labels: clean.clear()
def after(a):
    u, l = U[a], L[a]; w = None
    if l['op'] in ('lq', 'lqi', 'lqd', 'mfir', 'mfp', 'rnext', 'rget', 'move', 'mr32') and l['ft']:
        src_ok = l['op'] in ('move', 'mr32') and (l['fs'] == 0 or l['fs'] in clean) and (l['dest'] == 15 or l['ft'] in clean)
        (clean.add if src_ok else clean.discard)(l['ft'])
    if u['op'] in ('add','sub','mul','madd','msub','opmsub') and u['fd']:
        if u['dest'] == 15 and u['op'] != 'opmsub': clean.add(u['fd'])
    if u['op'] in ('max', 'mini') and u['fd']: clean.discard(u['fd'])
    if u['op'] in ('itof', 'ftoi', 'abs') and u['ft']: (clean.add if u['op'] == 'itof' and u['dest'] == 15 else clean.discard)(u['ft'])
def up(a):
    """returns (compute, commit)"""
    u = U[a]; op, b, m = u['op'], u['bc'], mask(u['dest']); fs, ft, fd = u['fs'], u['ft'], u['fd']
    if op == 'nop': return '', ''
    t = {'q': '_mm_set1_ps(RQ())', 'i': '_mm_set1_ps(I)', '': vf(ft)}.get(b) if b in ('q', 'i', '') else None
    if t is None and isinstance(b, str): t = f'_mm_shuffle_ps({vf(ft)},{vf(ft)},{"xyzw".index(b) * 0x55})'
    if op == 'clip': return f'CLIP({vf(fs)},{vf(ft)});', ''
    if op == 'itof': return f'__m128 u=vu_itof({vf(fs)},{b});', f'vu_wr<{m}>({vf(ft)},u);' if ft else ''
    if op == 'ftoi': return f'__m128 u=vu_ftoi({vf(fs)},{b});', f'vu_wr<{m}>({vf(ft)},u);' if ft else ''
    if op == 'abs': return f'__m128 u=vu_abs({vf(fs)});', f'vu_wr<{m}>({vf(ft)},u);' if ft else ''
    if op in ('max', 'mini'): return f'__m128 u=vu_{op}({vf(fs)},{t});', f'vu_wr<{m}>({vf(fd)},u);' if fd else ''
    if op in ('opmula', 'opmsub'):
        e = f'vu_mul(_mm_shuffle_ps({vf(fs)},{vf(fs)},_MM_SHUFFLE(3,0,2,1)),_mm_shuffle_ps({vf(ft)},{vf(ft)},_MM_SHUFFLE(3,1,0,2)))'; m = 7
        if op == 'opmsub': e = f'vu_sub(acc,{e})'
        dst = 'acc' if op == 'opmula' else vf(fd) if fd else None
    else:
        acc = op in ('adda','suba','mula','madda','msuba'); k = op[:-1] if acc else op
        ca = int(fs == 0 or fs in clean); cb = int(b in ('q',) or (b not in ('i',) and (ft == 0 or ft in clean)))
        e = f'vu_fmacx<FM_{k.upper()},{ca},{cb}>(acc,{vf(fs)},{t})'; dst = 'acc' if acc else vf(fd) if fd else None
    return f'__m128 u={e};' + (f'MAC(vu_macflags(u,{m}));' if a in need else ''), f'vu_wr<{m}>({dst},u);' if dst else ''
def lo(a):
    l = L[a]; o = l['op']; m = mask(l.get('dest', 0)); ft, fs, fd = l.get('ft', 0), l.get('fs', 0), l.get('fd', 0); it, is_, id_ = ft & 15, fs & 15, fd & 15
    W = lambda r, e: f'{vi(r)}=(u16)({e});' if r else ''
    # a VF written by both halves keeps the upper result
    u = U[a]; ud = (u['ft'] if u['op'] in ('itof','ftoi','abs') else u['fd'] if u['op'] not in ('nop','clip') and not u['op'].endswith('a') else 0) if u['op'] != 'nop' else 0
    VW = lambda r, e: f'vu_wr<{m}>({vf(r)},{e});' if r and not (r == ud) else ''
    if o in ('nop', 'loi'): return ''
    if o == 'lq': return VW(ft, f'LQ({vi(is_)}+({l["imm11"]}))')
    if o == 'lqi': return VW(ft, f'LQ({vi(is_)})') + W(is_, f'{vi(is_)}+1')
    if o == 'lqd': return W(is_, f'{vi(is_)}-1') + VW(ft, f'LQ({vi(is_)})')
    if o == 'sq': return f'SQ<{m}>({vi(it)}+({l["imm11"]}),{vf(fs)});'
    if o == 'sqi': return f'SQ<{m}>({vi(it)},{vf(fs)});' + W(it, f'{vi(it)}+1')
    if o == 'sqd': return W(it, f'{vi(it)}-1') + f'SQ<{m}>({vi(it)},{vf(fs)});'
    lane = {1: 0, 2: 1, 4: 2, 8: 3}
    if o == 'ilw': return W(it, f'MW({vi(is_)}+({l["imm11"]}),{lane[m]})')
    if o == 'ilwr': return W(it, f'MW({vi(is_)},{lane[m]})')
    if o == 'isw': return f'ISW({vi(is_)}+({l["imm11"]}),{m},{vi(it)});'
    if o == 'iswr': return f'ISW({vi(is_)},{m},{vi(it)});'
    if o == 'iaddiu': return W(it, f'{vi(is_)}+{l["imm15"]}')
    if o == 'isubiu': return W(it, f'{vi(is_)}-{l["imm15"]}')
    if o == 'iaddi': return W(it, f'{vi(is_)}+({l["imm5"]})')
    if o in ('iadd','isub','iand','ior'): return W(id_, f'{vi(is_)}{dict(iadd="+", isub="-", iand="&", ior="|")[o]}{vi(it)}')
    if o == 'move': return VW(ft, vf(fs))
    if o == 'mr32': return VW(ft, f'_mm_shuffle_ps({vf(fs)},{vf(fs)},0x39)')
    if o == 'mtir': return W(it, f'LANE({vf(fs)},{l["fsf"]})')
    if o == 'mfir': return VW(ft, f'_mm_castsi128_ps(_mm_set1_epi32((s16){vi(is_)}))')
    F = lambda r, k: f'vu_f(LANE({vf(r)},{k}))'
    if o == 'div': return f'SETQ(vu_div1({F(fs, l["fsf"])},{F(ft, l["ftf"])},&st),7);'
    if o == 'sqrt': return f'SETQ(vu_sqrt1({F(ft, l["ftf"])},&st),7);'
    if o == 'waitq': return 'WAITQ();'
    if o == 'waitp': return 'WAITP();'
    if o == 'mfp': return VW(ft, '_mm_set1_ps(RP())')
    if o == 'eexp': return f'SETP(vu_eexp({F(fs, l["fsf"])}),44);'
    if o == 'esin': return f'SETP(vu_esin({F(fs, l["fsf"])}),29);'
    if o == 'erleng': return f'SETP(vu_erleng({vf(fs)}),24);'
    if o == 'rinit': return f'r=0x3f800000u|(LANE({vf(fs)},{l["fsf"]})&0x7fffffu);'
    if o == 'rxor': return f'r=0x3f800000u|((r^LANE({vf(fs)},{l["fsf"]}))&0x7fffffu);'
    if o in ('rnext', 'rget'): return ('RNEXT();' if o == 'rnext' else '') + VW(ft, '_mm_castsi128_ps(_mm_set1_epi32((s32)r))')
    if o == 'fcset': return f'FCSET({l["imm24"]}u);'
    if o == 'fcand': return f'vi1=(RCLIP()&{l["imm24"]}u)!=0;'
    if o == 'fcor': return f'vi1=((RCLIP()|{l["imm24"]}u)&0xffffffu)==0xffffffu;'
    if o == 'fcget': return W(it, 'RCLIP()&0xfff')
    if o == 'fmand': return W(it, f'RMAC()&{vi(is_)}')
    if o == 'xtop': return W(it, 'vu1_top')
    if o == 'xitop': return W(it, 'vu1_itop')
    if o == 'xgkick': return f'KICK({vi(is_)});'
    raise SystemExit(f'VU1 {a:#x}: {o} not implemented')
def stall(a):
    """Waits in the lower half hold back the whole pair, so the upper half already sees the new Q or P."""
    o = L[a]['op']
    return 'WAITQ();' if o in ('waitq', 'div', 'sqrt', 'rsqrt') else 'WAITP();' if o in ('waitp', 'eexp', 'esin', 'erleng') else ''
def ins(a, extra=''):
    track(a); c, k = up(a); s = lo(a); after(a)
    t = f'{{cy++;{stall(a)}{c}{extra}{s}{k}}}'
    if U[a]['I']: t += f'I=vu_f(0x{P[a][0]:08x}u);'
    return t
o = ['#include "vu1_rt.h"', 'void vu1_program(u32 pc){ VU1_ENTER();', 'dispatch: switch(pc){' + ''.join(f'case {a}:goto L{a};' for a in entries) + 'default:fatal("VU1 entered at unknown address %x",pc);}']
a = 0
while a < N:
    if a in labels: o.append(f'L{a}:;'); clean.clear()
    op = L[a]['op']
    if op in BRANCH:
        l = L[a]; ft, fs = l['ft'] & 15, l['fs'] & 15; t = tgt(a)
        A, B2 = vi(fs), vi(ft)
        prev = writes_vi(L[a - 1]) if a and L[a - 1]['op'] not in ('ilw', 'ilwr', 'xtop', 'xitop', 'fmand', 'fcget', 'fcand', 'fcor', 'mtir') and a not in labels else 0
        if prev and op not in ('b', 'bal'):   # an integer result is not yet visible to a branch in the very next instruction
            o[-1] = f'u16 pv{a}={vi(prev)};' + o[-1]
            if fs == prev: A = f'pv{a}'
            if ft == prev: B2 = f'pv{a}'
        cond = {'ibeq': f'{A}=={B2}', 'ibne': f'{A}!={B2}', 'ibltz': f'(s16){A}<0', 'ibgtz': f'(s16){A}>0', 'iblez': f'(s16){A}<=0', 'ibgez': f'(s16){A}>=0'}.get(op)
        track(a); c, k = up(a); after(a)
        if U[a]['E'] or U[a + 1]['E']: raise SystemExit(f'VU1 E bit around a branch at {a:#x}')
        if L[a + 1]['op'] in BRANCH: raise SystemExit(f'VU1 branch in a delay slot at {a:#x}')
        link = f'{vi(ft)}={a + 2};' if op == 'bal' else ''
        o.append(f'{{bool b={cond or "true"};u32 j={A if op in ("jr", "jalr") else 0};(void)j;{{cy++;{c}{k}}}{link}{ins(a + 1)}if(b){{' + ('pc=j;goto dispatch;' if op in ('jr', 'jalr') else f'goto L{t};') + '}}')
        if a + 1 in labels: o.insert(len(o), f'goto X{a};L{a + 1}:;{ins(a + 1)}X{a}:;')
        a += 2; continue
    o.append(ins(a))
    if U[a]['E']: o.append(ins(a + 1) + f'pc={a + 2};goto done;'); a += 2; continue
    a += 1
o.append('done: VU1_LEAVE(); }')
import struct
o.append('extern const u32 vu1_code_hash=' + str(sum((i + 1) * (P[i][0] * 31 + P[i][1]) for i in range(N)) & 0xffffffff) + f'u; extern const u32 vu1_code_len={N};')
t = '\n'.join(o) + '\n'; p = os.path.join(sys.argv[2], 'vu1_code.cpp')
if not os.path.exists(p) or open(p).read() != t: open(p, 'w', newline='\n').write(t)
print(f'VU1: {N} instructions, {len(entries)} entries, {len(need)} flag-producing FMACs')
