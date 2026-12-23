"""Static recompiler: PS2 EE (R5900) .text -> C++.
usage: ee_recomp.py EXTRACTED_DIR OUTPUT_DIR
Every EE function becomes `void f_ADDR(EE* c, u32 entry)`. `entry` selects an internal label so that jump tables,
branches that leave a function, and calls into the middle of one all resolve without guessing."""
import sys, os, struct, bisect, glob
from r5900 import decode

ELF, OUT = os.path.join(sys.argv[1], 'SCUS_971.67'), sys.argv[2]
NFILES = 24
d = open(ELF, 'rb').read()
sh = [struct.unpack('<10I', d[struct.unpack('<I', d[32:36])[0] + i * 40:][:40]) for i in range(struct.unpack('<H', d[48:50])[0])]
stro = sh[struct.unpack('<H', d[50:52])[0]][4]
sec = {d[stro + s[0]:d.index(b'\0', stro + s[0])].decode(): s for s in sh}
B, OFF, SZ = sec['.text'][3], sec['.text'][4], sec['.text'][5]
N = SZ // 4
E = B + N * 4
W = struct.unpack(f'<{N}I', d[OFF:OFF + N * 4])
M = [decode(x) for x in W]
bad = [hex(B + i * 4) for i, n in enumerate(M) if n is None]
if bad:
    raise SystemExit('undecodable instructions at ' + ' '.join(bad[:20]))

simm = lambda x: ((x & 0xffff) ^ 0x8000) - 0x8000
BR = {'beq','bne','blez','bgtz','bltz','bgez','bltzal','bgezal','bc1f','bc1t','bc0f','bc0t','bc2f','bc2t'}
BRL = {'beql','bnel','blezl','bgtzl','bltzl','bgezl','bltzall','bgezall','bc1fl','bc1tl','bc2fl','bc2tl'}
idx = lambda a: (a - B) >> 2
def btarget(i):
    return B + i * 4 + 4 + simm(W[i]) * 4 if M[i] != 'j' else (W[i] & 0x3ffffff) << 2

# ---- function discovery ----
def words(buf):
    n = len(buf) // 4
    return [x for x in struct.unpack(f'<{n}I', buf[:n * 4]) if B <= x < E and x % 4 == 0]
def after_end(a):
    i = idx(a) - 1
    while i > 0 and W[i] == 0:
        i -= 1
    return any(k >= 0 and (M[k] == 'jr' and (W[k] >> 21 & 31) == 31 or M[k] in ('j', 'eret')) for k in (i, i - 1))
refs = set()
for n in ('.data', '.rodata', '.sdata'):
    refs |= set(words(d[sec[n][4]:sec[n][4] + sec[n][5]]))
for p in glob.glob(os.path.join(sys.argv[1], 'MDL', '*.OLM')):
    refs |= set(words(open(p, 'rb').read()))
for i, x in enumerate(W):
    if M[i] == 'lui':
        r = x >> 16 & 31
        for k in range(i + 1, min(i + 16, N)):
            if M[k] in ('addiu', 'ori') and (W[k] >> 21 & 31) == r:
                v = ((x & 0xffff) << 16) + (simm(W[k]) if M[k] == 'addiu' else W[k] & 0xffff)
                if B <= v < E and v % 4 == 0:
                    refs.add(v)
                break
starts = {B, struct.unpack('<I', d[24:28])[0]}
starts |= {(x & 0x3ffffff) << 2 for x, n in zip(W, M) if n == 'jal'}
starts |= {a for a in refs if a % 8 == 0 and after_end(a)}
S = sorted(starts)
owner = lambda a: S[bisect.bisect_right(S, a) - 1]
labels, entries = {s: set() for s in S}, {s: set() for s in S}
for a in refs:
    if a not in starts:
        labels[owner(a)].add(a); entries[owner(a)].add(a)
# Any code that follows a function's end may be a function reached only through a computed pointer, so it is always enterable.
for i, n in enumerate(M):
    if (n == 'jr' and (W[i] >> 21 & 31) == 31) or n in ('j', 'eret'):
        k = i + 2
        while k < N and W[k] == 0: k += 1
        a = B + k * 4
        if k < N and a % 8 == 0 and a not in starts:
            labels[owner(a)].add(a); entries[owner(a)].add(a)
for i, n in enumerate(M):
    if n in BR or n in BRL or n == 'j':
        t, a = btarget(i), B + i * 4
        if not B <= t < E:
            raise SystemExit(f'branch out of text at {a:#x}')
        if t in starts and owner(a) != t:
            continue
        labels[owner(t)].add(t)
        if owner(t) != owner(a):
            entries[owner(t)].add(t)
    if n in ('jalr',) or n == 'syscall':
        pass

# ---- instruction emission ----
def emit(i):
    """C++ for one non-control instruction."""
    x, n, a = W[i], M[i], B + i * 4
    rs, rt, rd, sa, im = x >> 21 & 31, x >> 16 & 31, x >> 11 & 31, x >> 6 & 31, simm(x)
    ui = x & 0xffff
    U, Sg, L, SL = (lambda r: f'U32({r})'), (lambda r: f'S32({r})'), (lambda r: f'U64({r})'), (lambda r: f'S64({r})')
    adr = f'(U32({rs})+{im})' if im >= 0 else f'(U32({rs})-{-im})'
    sx = lambda e: f'(s64)(s32)({e})'
    def w(r, e):
        return f'U64({r})={e};' if r else ''
    if n in ('nop', 'sync', 'cache', 'pref', 'vnop', 'vwaitq'):
        return ''
    alu = {'addu': f'{U(rs)}+{U(rt)}', 'add': f'{U(rs)}+{U(rt)}', 'subu': f'{U(rs)}-{U(rt)}', 'sub': f'{U(rs)}-{U(rt)}',
           'sll': f'{U(rt)}<<{sa}', 'srl': f'{U(rt)}>>{sa}', 'sra': f'{Sg(rt)}>>{sa}', 'sllv': f'{U(rt)}<<({U(rs)}&31)',
           'srlv': f'{U(rt)}>>({U(rs)}&31)', 'srav': f'{Sg(rt)}>>({U(rs)}&31)'}
    if n in alu:
        return w(rd, sx(alu[n]))
    alu = {'daddu': f'{L(rs)}+{L(rt)}', 'dadd': f'{L(rs)}+{L(rt)}', 'dsubu': f'{L(rs)}-{L(rt)}', 'dsub': f'{L(rs)}-{L(rt)}',
           'and': f'{L(rs)}&{L(rt)}', 'or': f'{L(rs)}|{L(rt)}', 'xor': f'{L(rs)}^{L(rt)}', 'nor': f'~({L(rs)}|{L(rt)})',
           'slt': f'{SL(rs)}<{SL(rt)}', 'sltu': f'{L(rs)}<{L(rt)}', 'dsll': f'{L(rt)}<<{sa}', 'dsrl': f'{L(rt)}>>{sa}', 'dsra': f'{SL(rt)}>>{sa}',
           'dsll32': f'{L(rt)}<<{sa + 32}', 'dsrl32': f'{L(rt)}>>{sa + 32}', 'dsra32': f'{SL(rt)}>>{sa + 32}',
           'dsllv': f'{L(rt)}<<({U(rs)}&63)', 'dsrlv': f'{L(rt)}>>({U(rs)}&63)', 'dsrav': f'{SL(rt)}>>({U(rs)}&63)',
           'mfhi': 'c->hi.d[0]', 'mflo': 'c->lo.d[0]', 'mfhi1': 'c->hi.d[1]', 'mflo1': 'c->lo.d[1]', 'mfsa': 'c->sa'}
    if n in alu:
        return w(rd, alu[n])
    alu = {'addiu': sx(f'{U(rs)}+(u32)({im})'), 'addi': sx(f'{U(rs)}+(u32)({im})'), 'daddiu': f'{L(rs)}+(s64)({im})', 'daddi': f'{L(rs)}+(s64)({im})',
           'slti': f'{SL(rs)}<(s64)({im})', 'sltiu': f'{L(rs)}<(u64)(s64)({im})', 'andi': f'{L(rs)}&{ui}u', 'ori': f'{L(rs)}|{ui}u', 'xori': f'{L(rs)}^{ui}u',
           'lui': sx(f'{ui << 16}u')}
    if n in alu:
        return w(rt, alu[n])
    if n == 'movz': return f'if({L(rt)}==0) {w(rd, L(rs))}' if rd else ''
    if n == 'movn': return f'if({L(rt)}!=0) {w(rd, L(rs))}' if rd else ''
    if n in ('mthi', 'mtlo'): return f'c->{n[2:]}.d[0]={L(rs)};'
    if n in ('mthi1', 'mtlo1'): return f'c->{n[2:4]}.d[1]={L(rs)};'
    if n in ('mult', 'multu', 'mult1', 'multu1', 'madd', 'maddu', 'madd1', 'maddu1'):
        k = 1 if n.endswith('1') else 0
        return f'op_{n.rstrip("1")}(c,{k},{U(rs)},{U(rt)});' + (w(rd, f'c->lo.d[{k}]'))
    if n in ('div', 'divu', 'div1', 'divu1'):
        return f'op_{n.rstrip("1")}(c,{1 if n.endswith("1") else 0},{U(rs)},{U(rt)});'
    if n == 'mtsa': return f'c->sa={U(rs)};'
    if n == 'mtsab': return f'c->sa=(({U(rs)}&15)^{im & 15});'
    if n == 'mtsah': return f'c->sa=((({U(rs)}&7)^{im & 7})<<1);'
    ld = {'lb': ('r8', '(s64)(s8)'), 'lbu': ('r8', ''), 'lh': ('r16', '(s64)(s16)'), 'lhu': ('r16', ''), 'lw': ('r32', '(s64)(s32)'), 'lwu': ('r32', ''), 'ld': ('r64', '')}
    if n in ld:
        f, cst = ld[n]
        return f'U64({rt})={cst}{f}(c,{adr});' if rt else f'(void){f}(c,{adr});'
    st = {'sb': ('w8', U), 'sh': ('w16', U), 'sw': ('w32', U), 'sd': ('w64', L)}
    if n in st:
        return f'{st[n][0]}(c,{adr},{st[n][1](rt)});'
    if n == 'lq': return f'c->r[{rt}].m=r128(c,{adr});' if rt else f'(void)r128(c,{adr});'
    if n == 'sq': return f'w128(c,{adr},c->r[{rt}].m);'
    if n in ('lwl', 'lwr', 'ldl', 'ldr'): return f'op_{n}(c,{rt},{adr});' if rt else ''
    if n in ('swl', 'swr', 'sdl', 'sdr'): return f'op_{n}(c,{rt},{adr});'
    if n == 'lwc1': return f'FI({rt})=r32(c,{adr});'
    if n == 'swc1': return f'w32(c,{adr},FI({rt}));'
    if n == 'lqc2': return f'c->vf[{rt}].m=r128(c,{adr});' if rt else ''
    if n == 'sqc2': return f'w128(c,{adr},c->vf[{rt}].m);'
    if n == 'mfc1': return w(rt, f'(s64)(s32)FI({rd})')
    if n == 'mtc1': return f'FI({rd})={U(rt)};'
    if n == 'cfc1': return w(rt, '(s64)(s32)c->fcr31' if rd == 31 else '0x2E30')
    if n == 'ctc1': return f'c->fcr31={U(rt)};' if rd == 31 else ''
    fd, fs, ft = sa, rd, rt
    f2 = {'add.s': 'fadd', 'sub.s': 'fsub', 'mul.s': 'fmul', 'max.s': 'fmaxs', 'min.s': 'fmins'}
    if n in f2: return f'F({fd})={f2[n]}(F({fs}),F({ft}));'
    if n == 'div.s': return f'F({fd})=fdiv(c,F({fs}),F({ft}));'
    if n == 'sqrt.s': return f'F({fd})=fsqrts(c,F({ft}));'
    if n == 'rsqrt.s': return f'F({fd})=frsqrt(c,F({fs}),F({ft}));'
    if n == 'mov.s': return f'FI({fd})=FI({fs});'
    if n == 'neg.s': return f'FI({fd})=FI({fs})^0x80000000u;'
    if n == 'abs.s': return f'FI({fd})=FI({fs})&0x7fffffffu;'
    if n == 'cvt.w.s': return f'FI({fd})=fcvtw(FI({fs}));'
    if n == 'cvt.s.w': return f'F({fd})=(float)(s32)FI({fs});'
    if n in ('adda.s', 'suba.s', 'mula.s'): return f'c->facc=f{n[:3]}(F({fs}),F({ft}));'
    if n in ('madd.s', 'msub.s'): return f'F({fd})=f{"add" if n[1] == "a" else "sub"}(c->facc,fmul(F({fs}),F({ft})));'
    if n in ('madda.s', 'msuba.s'): return f'c->facc=f{"add" if n[1] == "a" else "sub"}(c->facc,fmul(F({fs}),F({ft})));'
    if n.startswith('c.'):
        e = {'c.eq.s': '==', 'c.lt.s': '<', 'c.le.s': '<='}.get(n)
        return f'fcond(c,{f"fc(F({fs})){e}fc(F({ft}))" if e else "false"});'
    if n in ('mfc0',): return w(rt, f'(s64)(s32)ee_mfc0(c,{rd})')
    if n == 'mtc0': return f'ee_mtc0(c,{rd},{U(rt)});'
    if n == 'ei': return 'ee_ei(c);'
    if n == 'di': return 'ee_di(c);'
    if n in ('eret', 'tlbr', 'tlbwi', 'tlbwr', 'tlbp', 'vcallms', 'vcallmsr'): return f'ee_trap(c,0x{a:x},"{n}");'
    if n == 'syscall': return f'ee_syscall(c,0x{a:x});'
    if n == 'break': return f'ee_trap(c,0x{a:x},"break");'
    if n == 'qmfc2': return f'c->r[{rt}].m=c->vf[{rd}].m;' if rt else ''
    if n == 'qmtc2': return f'c->vf[{rd}].m=c->r[{rt}].m;' if rd else ''
    if n == 'cfc2': return w(rt, f'(s64)(s32)vu0_cfc(c,{rd})')
    if n == 'ctc2': return f'vu0_ctc(c,{rd},{U(rt)});'
    if n[0] == 'v' and (x >> 26) == 18:
        return emit_vu0(n, x, a)
    # MMI: helpers take/return __m128i
    R = lambda r: f'c->r[{r}].m'
    if n in ('psllh', 'psrlh', 'psrah', 'psllw', 'psrlw', 'psraw'):
        return f'{R(rd)}=mmi_{n}({R(rt)},{sa});' if rd else ''
    if n in ('prot3w', 'pexew', 'pexch', 'pexcw', 'pexeh', 'prevh', 'pcpyh', 'pext5', 'ppac5', 'pabsw', 'pabsh'):
        return f'{R(rd)}=mmi_{n}({R(rt)});' if rd else ''
    if n == 'qfsrv': return f'{R(rd)}=mmi_qfsrv({R(rs)},{R(rt)},c->sa);' if rd else ''
    if n in ('phmadh', 'pmfhi', 'pmflo', 'pmthi', 'pmtlo', 'pmaddh', 'pmulth', 'pmultw', 'pmaddw', 'pdivw') or n.startswith('pmfhl') or n == 'pmthl':
        return f'mmi_{n.replace(".", "_")}(c,{rd},{rs},{rt});'
    return f'{R(rd)}=mmi_{n}({R(rs)},{R(rt)});' if rd else ''

def emit_vu0(n, x, a):
    dest, ft, fs, fd = x >> 21 & 15, x >> 16 & 31, x >> 11 & 31, x >> 6 & 31
    m = (dest >> 3 & 1) | (dest >> 1 & 2) | (dest << 1 & 4) | (dest << 3 & 8)  # xyzw -> SSE lane mask
    fsf, ftf = x >> 21 & 3, x >> 23 & 3
    v = lambda r: f'c->vf[{r}].m128'
    b = n[1:]
    if b in ('div', 'sqrt', 'rsqrt'): return f'vu0_{b}(c,c->vf[{fs}].f[{fsf}],c->vf[{ft}].f[{ftf}]);'
    if b == 'move': return f'vu_wr<{m}>({v(ft)},{v(fs)});' if ft else ''
    if b == 'mr32': return f'vu_wr<{m}>({v(ft)},_mm_shuffle_ps({v(fs)},{v(fs)},0x39));' if ft else ''
    if b == 'abs': return f'vu_wr<{m}>({v(ft)},vu_abs({v(fs)}));' if ft else ''
    if b.startswith('itof'): return f'vu_wr<{m}>({v(ft)},vu_itof({v(fs)},{b[4:]}));' if ft else ''
    if b.startswith('ftoi'): return f'vu_wr<{m}>({v(ft)},vu_ftoi({v(fs)},{b[4:]}));' if ft else ''
    if b == 'clipw': return f'vu0_clip(c,{v(fs)},{v(ft)});'
    if b == 'opmula': return f'vu0_opmula(c,{v(fs)},{v(ft)});'
    if b == 'opmsub': return f'vu0_opmsub(c,{fd},{v(fs)},{v(ft)});'
    if b == 'mtir': return f'c->vi[{ft}]=(u16)c->vf[{fs}].w[{fsf}];' if ft else ''
    if b == 'mfir': return f'vu_wr<{m}>({v(ft)},_mm_castsi128_ps(_mm_set1_epi32((s16)c->vi[{fs}])));' if ft else ''
    if b == 'rinit': return f'c->vr=0x3F800000u|(c->vf[{fs}].w[{fsf}]&0x7FFFFFu);'
    if b == 'rxor': return f'c->vr=0x3F800000u|((c->vr^c->vf[{fs}].w[{fsf}])&0x7FFFFFu);'
    if b in ('rnext', 'rget'):
        return ('vu0_rnext(c);' if b == 'rnext' else '') + (f'vu_wr<{m}>({v(ft)},_mm_castsi128_ps(_mm_set1_epi32((s32)c->vr)));' if ft else '')
    # FMAC family: name = op [a] [suffix]
    for op in ('madd', 'msub', 'mini', 'add', 'sub', 'mul', 'max'):
        if b.startswith(op):
            rest = b[len(op):]
            break
    else:
        raise SystemExit(f'VU0 op {n} at {a:#x} not implemented')
    acc = rest.startswith('a')
    rest = rest[1:] if acc else rest
    if rest in ('x', 'y', 'z', 'w'):
        k = 'xyzw'.index(rest) * 0x55
        t = f'_mm_shuffle_ps({v(ft)},{v(ft)},{k})'
    elif rest == 'q': t = '_mm_set1_ps(c->vq)'
    elif rest == 'i': t = '_mm_set1_ps(c->vI)'
    elif rest == '': t = v(ft)
    else: raise SystemExit(f'VU0 op {n} at {a:#x} not implemented')
    if op in ('max', 'mini'):
        return f'vu_wr<{m}>({v(fd)},vu_{op}({v(fs)},{t}));' if fd else ''
    return f'vu0_fmac<{m},FM_{op.upper()}>(c,{"c->vacc.m128" if acc else (v(fd) if fd else "c->vdummy.m128")},{v(fs)},{t});'

def cond(i):
    x, n = W[i], M[i].rstrip('l') if M[i] in BRL else M[i]
    rs, rt = x >> 21 & 31, x >> 16 & 31
    n = {'bltza': 'bltzal', 'bgeza': 'bgezal'}.get(n, n)
    return {'beq': f'U64({rs})==U64({rt})', 'bne': f'U64({rs})!=U64({rt})', 'blez': f'S64({rs})<=0', 'bgtz': f'S64({rs})>0',
            'bltz': f'S64({rs})<0', 'bgez': f'S64({rs})>=0', 'bltzal': f'S64({rs})<0', 'bgezal': f'S64({rs})>=0',
            'bc1f': '!(c->fcr31&0x800000)', 'bc1t': '(c->fcr31&0x800000)!=0', 'bc0f': '!ee_cpcond0(c)', 'bc0t': 'ee_cpcond0(c)'}[n]

# Entry points that report to the runtime's log when tracing is on; they never change behaviour.
TRACE = {0x17db60: 'ee_trace_printf'}
CTRL = BR | BRL | {'j', 'jal', 'jr', 'jalr'}
def gen(fi):
    s = S[fi]; e = S[fi + 1] if fi + 1 < len(S) else E
    lab, ent = labels[s], entries[s]
    o = [f'void f_{s:08x}(EE* c,u32 entry){{']
    if ent:
        o.append('switch(entry){' + ''.join(f'case 0x{a:x}:goto L_{a:x};' for a in sorted(ent)) + 'default:break;}')
    o.append('ENTER(c);')
    if s in TRACE: o.append(f'if(UNLIKELY(g_verbose)) {TRACE[s]}(c);')
    def goto(t, a):
        if s <= t < e and not (t == s and t not in lab):
            return (f'BACK(c);' if t <= a else '') + f'goto L_{t:x};'
        o2 = owner(t)
        return f'TAIL(f_{o2:08x}(c,{"0" if t == o2 else hex(t)}));'
    i, end, cyc, live = idx(s), idx(e), 0, True
    def flush():
        nonlocal cyc
        if cyc: o.append(f'c->cyc-={cyc};')
        cyc = 0
    while i < end:
        a = B + i * 4
        if a in lab:
            flush(); o.append(f'L_{a:x}:;'); live = True
        n = M[i]
        if not live:       # unreachable padding or data between functions
            i += 1; continue
        if n not in CTRL:
            cyc += 1
            t = emit(i)
            if n in ('syscall',): flush()
            if t: o.append(t)
            i += 1; continue
        ds = i + 1
        dcode = emit(ds) if ds < N and M[ds] not in CTRL else None
        if dcode is None:
            raise SystemExit(f'control instruction in delay slot at {a + 4:#x}')
        cyc += 2; flush()
        x = W[i]; rs, rd = x >> 21 & 31, x >> 11 & 31
        if n == 'j':
            o.append(dcode + goto(btarget(i), a)); live = False
        elif n == 'jal':
            t = (x & 0x3ffffff) << 2
            o.append(f'U64(31)=0x{a + 8:x};{dcode}f_{t:08x}(c,0);')
        elif n == 'jalr':
            o.append(f'{{u32 t=U32({rs});' + (f'U64({rd})=0x{a + 8:x};' if rd else '') + f'{dcode}CALL(c,t,0x{a:x});}}')
        elif n == 'jr':
            if rs == 31:
                o.append(dcode + 'return;')
            else:
                o.append(f'{{u32 t=U32({rs});{dcode}switch(t){{' + ''.join(f'case 0x{q:x}:goto L_{q:x};' for q in sorted(ent)) + f'default:TAILDYN(c,t,0x{a:x});}}}}')
            live = False
        else:
            t = btarget(i)
            link = f'U64(31)=0x{a + 8:x};' if n.startswith(('bltzal', 'bgezal')) else ''
            if link: raise SystemExit(f'branch-and-link at {a:#x} not implemented')
            always = n in ('beq', 'beql') and rs == (x >> 16 & 31)
            if n in BRL:
                o.append(f'if({cond(i)}){{{dcode}{goto(t, a)}}}')
            elif always:
                o.append(dcode + goto(t, a)); live = False
            else:
                o.append(f'{{bool b={cond(i)};{dcode}if(b){{{goto(t, a)}}}}}')
        # A delay slot that is itself a branch target gets its own copy
        if B + ds * 4 in lab and ds < end:
            if live: o.append(f'goto N_{ds:x};')
            o.append(f'L_{B + ds * 4:x}:;{dcode}N_{ds:x}:;'); live = True
        i += 2
    flush()
    if live:   # falls through into the next function
        o.append(f'TAIL(f_{e:08x}(c,0));' if e < E else 'ee_trap(c,0,"ran off end of text");')
    o.append('}')
    return '\n'.join(o)

os.makedirs(OUT, exist_ok=True)
def write(name, text):       # leave unchanged files alone so rebuilds stay incremental
    p = os.path.join(OUT, name)
    if os.path.exists(p) and open(p, encoding='utf-8').read() == text:
        return
    open(p, 'w', encoding='utf-8', newline='\n').write(text)
write('ee_funcs.h', '#pragma once\n#include "ee_ops.h"\n' + '\n'.join(f'void f_{s:08x}(EE*,u32);' for s in S) + '\n')
size = lambda i: (S[i + 1] if i + 1 < len(S) else E) - S[i]
files, cur, acc = [], [], 0
for i in range(len(S)):
    cur.append(i); acc += size(i)
    if acc >= SZ / NFILES:
        files.append(cur); cur, acc = [], 0
if cur: files.append(cur)
for k, fs in enumerate(files):
    write(f'ee_{k:02d}.cpp', '#include "ee_funcs.h"\n' + '\n'.join(gen(i) for i in fs) + '\n')
ents = [(s, s) for s in S] + [(a, s) for s in S for a in entries[s]]
write('ee_table.cpp', '#include "ee_funcs.h"\nextern const EEEntry ee_entries[]={\n' + '\n'.join(f'{{0x{a:x},f_{s:08x}}},' for a, s in sorted(ents)) + f'\n}};\nextern const u32 ee_entry_count={len(ents)};\n')
print(f'EE: {len(S)} functions, {len(ents) - len(S)} internal entries, {N} instructions, {len(files)} files')
