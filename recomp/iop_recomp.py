"""Static recompiler for the PS2 IOP (R3000A) sound modules -> C++.
usage: iop_recomp.py EXTRACTED_DIR OUTPUT_DIR
Modules are linked at fixed IOP addresses here; the runtime loads the module data from the disc and applies the same relocations."""
import sys, os, struct, bisect
MODS = ['LIBSD', 'SDRDRV', 'MODMIDI', 'MODHSYN', 'MODMSIN', 'WAVE2PS2', 'TAPCTRL']
OUT = sys.argv[2]
base, mods = 0x10000, {}
simm = lambda x: ((x & 0xffff) ^ 0x8000) - 0x8000

class Mod: pass
for n in MODS:
    d = open(os.path.join(sys.argv[1], 'IRX', n + '.IRX'), 'rb').read()
    m = Mod(); m.name = n; m.base = base
    h = struct.unpack('<16sHHIIIIIHHHHHH', d[:52])
    ph = [struct.unpack('<8I', d[h[5] + i * h[9]:][:32]) for i in range(h[10])]
    load = [p for p in ph if p[0] == 1][0]
    sh = [struct.unpack('<10I', d[h[6] + i * 40:][:40]) for i in range(h[12])]
    st = sh[h[13]][4]
    name = lambda s: d[st + s[0]:d.index(b'\0', st + s[0])].decode()
    img = bytearray(d[load[1]:load[1] + load[4]] + bytes(load[5] - load[4]))
    sec = {name(s): s for s in sh}
    m.text = (sec['.text'][3], sec['.text'][3] + sec['.text'][5]); m.entry = base + h[4]
    g = lambda o: struct.unpack_from('<I', img, o)[0]
    p = lambda o, v: struct.pack_into('<I', img, o, v & 0xffffffff)
    m.refs = set(); hi = []
    for s in sh:
        if s[1] != 9: continue
        for j in range(s[5] // 8):
            o, info = struct.unpack('<II', d[s[4] + j * 8:][:8]); t = info & 255; x = g(o)
            if t == 2: p(o, x + base); m.refs.add(x + base)
            elif t == 4: p(o, (x & 0xfc000000) | (((x & 0x3ffffff) + (base >> 2)) & 0x3ffffff))
            elif t == 5: hi.append(o)
            elif t == 6:
                for q in hi:
                    y = g(q); v = ((y & 0xffff) << 16) + simm(x) + base
                    p(q, (y & 0xffff0000) | (((v + 0x8000) >> 16) & 0xffff)); m.refs.add(v & 0xffffffff)
                hi = [] ; m.last = (((x & 0xffff) + base) & 0xffff)
                p(o, (x & 0xffff0000) | m.last)
            else: raise SystemExit(f'{n}: relocation type {t}')
    m.img = img; m.W = struct.unpack(f'<{(m.text[1] - m.text[0]) // 4}I', img[m.text[0]:m.text[1]])
    m.imports, m.exports = {}, {}
    i, W = 0, m.W
    while i < len(W):
        if W[i] in (0x41e00000, 0x41c00000):
            lib = struct.pack('<2I', W[i + 3], W[i + 4]).rstrip(b'\0').decode(); j = i + 5
            if W[i] == 0x41e00000:
                while W[j] == 0x03e00008: m.imports[base + m.text[0] + j * 4] = (lib, W[j + 1] & 0xffff); j += 2
            else:
                k = 0
                while W[j]: m.exports[k] = W[j]; j += 1; k += 1
                m.lib = lib
            m.data_end = i; i = j
        else: i += 1
    mods[n] = m
    base = (base + load[5] + 0xfff) & ~0xfff
libs = {m.lib: m for m in mods.values() if hasattr(m, 'lib')}
END = base

def emit(x, a):
    op, fn, rs, rt, rd, sa, im = x >> 26, x & 63, x >> 21 & 31, x >> 16 & 31, x >> 11 & 31, x >> 6 & 31, simm(x)
    R, S = (lambda r: f'R({r})'), (lambda r: f'(s32)R({r})')
    w = lambda r, e: f'R({r})={e};' if r else ''
    if x == 0: return ''
    if op == 0:
        t = {0: f'{R(rt)}<<{sa}', 2: f'{R(rt)}>>{sa}', 3: f'(u32)({S(rt)}>>{sa})', 4: f'{R(rt)}<<({R(rs)}&31)', 6: f'{R(rt)}>>({R(rs)}&31)', 7: f'(u32)({S(rt)}>>({R(rs)}&31))',
             16: 'c->hi', 18: 'c->lo', 32: f'{R(rs)}+{R(rt)}', 33: f'{R(rs)}+{R(rt)}', 34: f'{R(rs)}-{R(rt)}', 35: f'{R(rs)}-{R(rt)}', 36: f'{R(rs)}&{R(rt)}', 37: f'{R(rs)}|{R(rt)}',
             38: f'{R(rs)}^{R(rt)}', 39: f'~({R(rs)}|{R(rt)})', 42: f'{S(rs)}<{S(rt)}', 43: f'{R(rs)}<{R(rt)}'}
        if fn in t: return w(rd, t[fn])
        if fn == 17: return f'c->hi={R(rs)};'
        if fn == 19: return f'c->lo={R(rs)};'
        if fn in (24, 25, 26, 27): return f'iop_{ {24: "mult", 25: "multu", 26: "div", 27: "divu"}[fn]}(c,{R(rs)},{R(rt)});'
        if fn in (12, 13): return f'iop_trap(c,0x{a:x});'
    ad = f'{R(rs)}+(u32)({im})'; ui = x & 0xffff
    t = {8: f'{R(rs)}+(u32)({im})', 9: f'{R(rs)}+(u32)({im})', 10: f'{S(rs)}<({im})', 11: f'{R(rs)}<(u32)({im})', 12: f'{R(rs)}&{ui}u', 13: f'{R(rs)}|{ui}u', 14: f'{R(rs)}^{ui}u', 15: f'{ui << 16}u'}
    if op in t: return w(rt, t[op])
    ld = {32: '(u32)(s32)(s8)iop_r8', 33: '(u32)(s32)(s16)iop_r16', 35: 'iop_r32', 36: 'iop_r8', 37: 'iop_r16'}
    if op in ld: return f'R({rt})={ld[op]}({ad});' if rt else f'(void){ld[op].split(")")[-1]}({ad});'
    if op in (34, 38): return f'iop_lw{"l" if op == 34 else "r"}(c,{rt},{ad});'
    if op in (42, 46): return f'iop_sw{"l" if op == 42 else "r"}(c,{rt},{ad});'
    if op in (40, 41, 43): return f'iop_w{ {40: 8, 41: 16, 43: 32}[op]}({ad},{R(rt)});'
    raise SystemExit(f'IOP instruction {x:08x} at {a:#x} not supported')

def kind(x):
    op = x >> 26
    if op == 0 and x & 63 in (8, 9): return 'jr' if x & 63 == 8 else 'jalr'
    return {1: 'bz', 2: 'j', 3: 'jal', 4: 'b', 5: 'b', 6: 'b', 7: 'b'}.get(op)

table, natives = [], set()
def gen(m):
    B = m.base + m.text[0]; N = len(m.W); E = B + N * 4; W = m.W
    stop = min([m.data_end * 4 + B] + [E]) if 0 else E
    starts = {m.entry} | {e for e in m.exports.values()}
    inT = lambda a: B <= a < E and a % 4 == 0
    # import/export tables are data
    data = set(m.imports) | {a + 4 for a in m.imports}
    i = 0
    while i < N:
        if W[i] in (0x41e00000, 0x41c00000):
            j = i + 5
            if W[i] == 0x41e00000:
                while W[j] == 0x03e00008: j += 2
            else:
                while W[j]: j += 1
            data |= {B + k * 4 for k in range(i, j + 1)}; i = j
        else: i += 1
    for i, x in enumerate(W):
        if B + i * 4 not in data and x >> 26 == 3: starts.add((x & 0x3ffffff) << 2)
    def after_end(a):
        i = (a - B) // 4 - 1
        while i > 0 and W[i] == 0: i -= 1
        return any(k >= 0 and (W[k] == 0x03e00008 or W[k] >> 26 == 2) for k in (i, i - 1))
    starts |= {a for a in m.refs if inT(a) and a not in data and after_end(a)}
    starts = {a for a in starts if inT(a) and a not in m.imports}
    S = sorted(starts); own = lambda a: S[bisect.bisect_right(S, a) - 1] if a >= S[0] else None
    lab = {s: set() for s in S}; ent = {s: set() for s in S}
    for a in m.refs:
        if inT(a) and a not in starts and a not in data and own(a): lab[own(a)].add(a); ent[own(a)].add(a)
    def target(i): return B + i * 4 + 4 + simm(W[i]) * 4 if W[i] >> 26 != 2 else (W[i] & 0x3ffffff) << 2
    for i, x in enumerate(W):
        a = B + i * 4
        if a in data or not own(a) or kind(x) not in ('bz', 'b', 'j'): continue
        t = target(i)
        if not inT(t) or t in m.imports: continue
        if t in starts and own(a) != t: continue
        lab[own(t)].add(t)
        if own(t) != own(a): ent[own(t)].add(t)
    def callee(t):
        if t in m.imports:
            lib, k = m.imports[t]
            if lib in libs: return f'g_{libs[lib].exports[k]:x}(c,0)'
            natives.add((lib, k)); return f'iop_native_{lib}(c,{k})'
        return f'g_{t:x}(c,0)'
    o = []
    for k, s in enumerate(S):
        e = S[k + 1] if k + 1 < len(S) else E
        o.append(f'void g_{s:x}(IOP* c,u32 entry){{')
        if ent[s]: o.append('switch(entry){' + ''.join(f'case 0x{a:x}:goto L_{a:x};' for a in sorted(ent[s])) + '}')
        i, live, cyc = (s - B) // 4, True, 0
        def go(t):
            if s <= t < e and t in lab[s]: return f'c->steps++;goto L_{t:x};'
            if t in m.imports: return f'{callee(t)};return;'
            q = own(t); return f'g_{q:x}(c,{"0" if q == t else hex(t)});return;'
        while B + i * 4 < e:
            a, x = B + i * 4, W[i]
            if a in lab[s]: o.append(f'L_{a:x}:;'); live = True
            if a in data: live = False
            if not live: i += 1; continue
            kd = kind(x)
            if not kd: o.append(emit(x, a)); i += 1; continue
            ds = emit(W[i + 1], a + 4) if not kind(W[i + 1]) else None
            if ds is None: raise SystemExit(f'{m.name}: branch in delay slot at {a:#x}')
            rs, rt = x >> 21 & 31, x >> 16 & 31
            if kd == 'j': o.append(ds + go(target(i))); live = False
            elif kd == 'jal': o.append(f'R(31)=0x{a + 8:x};{ds}{callee((x & 0x3ffffff) << 2)};')
            elif kd == 'jalr': o.append(f'{{u32 t=R({rs});R({x >> 11 & 31})=0x{a + 8:x};{ds}iop_call(c,t);}}')
            elif kd == 'jr':
                if rs == 31: o.append(ds + 'return;')
                else: o.append(f'{{u32 t=R({rs});{ds}switch(t){{' + ''.join(f'case 0x{q:x}:goto L_{q:x};' for q in sorted(ent[s])) + 'default:iop_call(c,t);return;}}')
                live = False
            else:
                op = x >> 26
                if op == 1:
                    if rt & 16: raise SystemExit('IOP branch and link')
                    cond = f'(s32)R({rs}){">=" if rt & 1 else "<"}0'
                else: cond = {4: f'R({rs})==R({rt})', 5: f'R({rs})!=R({rt})', 6: f'(s32)R({rs})<=0', 7: f'(s32)R({rs})>0'}[op]
                if op == 4 and rs == rt: o.append(ds + go(target(i))); live = False
                else: o.append(f'{{bool b={cond};{ds}if(b){{{go(target(i))}}}}}')
            if a + 4 in lab[s]:
                if live: o.append(f'goto N_{a + 4:x};')
                o.append(f'L_{a + 4:x}:;{ds}N_{a + 4:x}:;'); live = True
            i += 2
        if live: o.append(f'g_{e:x}(c,0);' if e < E else 'iop_trap(c,0);')
        o.append('}')
        table.extend([(s, s)] + [(a, s) for a in ent[s]])
    return S, '\n'.join(x for x in o if x)

os.makedirs(OUT, exist_ok=True)
def write(n, t):
    p = os.path.join(OUT, n)
    if not os.path.exists(p) or open(p, encoding='utf-8').read() != t: open(p, 'w', encoding='utf-8', newline='\n').write(t)
allS, code = [], []
for m in mods.values():
    S, t = gen(m); allS += S; code.append(t)
write('iop_funcs.h', '#pragma once\n#include "iop_ops.h"\n' + '\n'.join(f'void g_{s:x}(IOP*,u32);' for s in allS) + '\n')
write('iop_code.cpp', '#include "iop_funcs.h"\n' + '\n'.join(code) + '\n')
write('iop_table.cpp', '#include "iop_funcs.h"\nextern const IOPEntry iop_entries[]={\n' + '\n'.join(f'{{0x{a:x},g_{s:x}}},' for a, s in sorted(table)) + f'\n}};\nextern const u32 iop_entry_count={len(table)};\n'
      'extern const IOPModule iop_modules[]={\n' + '\n'.join(f'{{"{m.name}",0x{m.base:x},0x{m.entry:x}}},' for m in mods.values()) + f'\n}};\nextern const u32 iop_module_count={len(mods)};\nextern const u32 iop_heap_start=0x{END:x};\n')
print(f'IOP: {len(allS)} functions, {sum(len(m.W) for m in mods.values())} words, heap from {END:#x}')
if len(sys.argv) > 3:
    for l in sorted({l for l, _ in natives}): print('  native', l, sorted(k for q, k in natives if q == l))
