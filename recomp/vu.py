"""VU microcode decoder: decode(lower, upper) -> (lower op dict, upper op dict)."""
UP = {}
for i, b in enumerate('xyzw'):
    for base, n in ((0,'add'),(4,'sub'),(8,'madd'),(12,'msub'),(16,'max'),(20,'mini'),(24,'mul')): UP[base + i] = (n, b)
UP.update({28:('mul','q'),29:('max','i'),30:('mul','i'),31:('mini','i'),32:('add','q'),33:('madd','q'),34:('add','i'),35:('madd','i'),36:('sub','q'),37:('msub','q'),38:('sub','i'),39:('msub','i'),
 40:('add',''),41:('madd',''),42:('mul',''),43:('max',''),44:('sub',''),45:('msub',''),46:('opmsub',''),47:('mini','')})
UX = {}
for i, b in enumerate('xyzw'):
    for base, n in ((0,'adda'),(4,'suba'),(8,'madda'),(12,'msuba'),(24,'mula')): UX[base + i] = (n, b)
UX.update({16:('itof',0),17:('itof',4),18:('itof',12),19:('itof',15),20:('ftoi',0),21:('ftoi',4),22:('ftoi',12),23:('ftoi',15),28:('mula','q'),29:('abs',''),30:('mula','i'),31:('clip','w'),
 32:('adda','q'),33:('madda','q'),34:('adda','i'),35:('madda','i'),36:('suba','q'),37:('msuba','q'),38:('suba','i'),39:('msuba','i'),40:('adda',''),41:('madda',''),42:('mula',''),44:('suba',''),45:('msuba',''),46:('opmula',''),47:('nop','')})
LO = {0:'lq',1:'sq',4:'ilw',5:'isw',8:'iaddiu',9:'isubiu',16:'fceq',17:'fcset',18:'fcand',19:'fcor',20:'fseq',21:'fsset',22:'fsand',23:'fsor',24:'fmeq',26:'fmand',27:'fmor',28:'fcget',
 32:'b',33:'bal',36:'jr',37:'jalr',40:'ibeq',41:'ibne',44:'ibltz',45:'ibgtz',46:'iblez',47:'ibgez'}
LF = {48:'iadd',49:'isub',50:'iaddi',52:'iand',53:'ior'}
LX = {48:'move',49:'mr32',52:'lqi',53:'sqi',54:'lqd',55:'sqd',56:'div',57:'sqrt',58:'rsqrt',59:'waitq',60:'mtir',61:'mfir',62:'ilwr',63:'iswr',64:'rnext',65:'rget',66:'rinit',67:'rxor',100:'mfp',104:'xtop',105:'xitop',108:'xgkick',
 112:'esadd',113:'ersadd',114:'eleng',115:'erleng',116:'eatanxy',117:'eatanxz',118:'esum',120:'esqrt',121:'ersqrt',122:'ercpr',123:'waitp',124:'esin',125:'eatan',126:'eexp'}
def fields(w): return dict(dest=w >> 21 & 15, ft=w >> 16 & 31, fs=w >> 11 & 31, fd=w >> 6 & 31)
def upper(w):
    f = fields(w); fn = w & 63
    f['op'], f['bc'] = UX.get((w >> 4 & 0x7c) | (w & 3), (None, '')) if fn >= 60 else UP.get(fn, (None, ''))
    f['I'], f['E'], f['M'], f['D'], f['T'] = (w >> 31) & 1, w >> 30 & 1, w >> 29 & 1, w >> 28 & 1, w >> 27 & 1
    return f
def lower(w):
    f = fields(w); op = w >> 25
    s11 = ((w & 0x7ff) ^ 0x400) - 0x400
    f['imm11'], f['imm15'], f['imm24'] = s11, (w >> 10 & 0x7800) | (w & 0x7ff), w & 0xffffff
    f['imm12'] = (w >> 10 & 0x800) | (w & 0x7ff); s5 = w >> 6 & 31; f['imm5'] = (s5 ^ 16) - 16
    f['fsf'], f['ftf'] = w >> 21 & 3, w >> 23 & 3
    if op == 64:
        fn = w & 63
        f['op'] = LX.get((w >> 4 & 0x7c) | (w & 3)) if fn >= 60 else LF.get(fn)
        if w == 0x8000033c: f['op'] = 'nop'
    else: f['op'] = LO.get(op)
    return f
def program(elf):
    """Return {address: (lower, upper)} from the MPG uploads in .vutext."""
    import struct
    v = elf[0x863a0:0x863a0 + 0x2850]; w = struct.unpack(f'<{len(v) // 4}I', v); prog = {}; i = 0
    while i < len(w):
        x = w[i]
        if x >> 24 == 0x4a and (i % 2 == 1):
            n, a = (x >> 16 & 255) or 256, x & 0xffff
            for k in range(n): prog[a + k] = (w[i + 1 + k * 2], w[i + 2 + k * 2])
            i += 1 + n * 2
        else: i += 1
    return prog
if __name__ == '__main__':
    import sys, collections
    p = program(open(sys.argv[1] + '/SCUS_971.67', 'rb').read()); cu, cl = collections.Counter(), collections.Counter()
    for a in sorted(p):
        u, l = upper(p[a][1]), lower(p[a][0]); cu[u['op']] += 1; cl['LOI' if u['I'] else l['op']] += 1
    print(len(p), 'instructions', hex(min(p)), hex(max(p))); print(cu); print(cl)
    print('E bits', [hex(a) for a in sorted(p) if upper(p[a][1])['E']], 'M/D/T', [hex(a) for a in p if upper(p[a][1])['M'] or upper(p[a][1])['D'] or upper(p[a][1])['T']])
    for a in sorted(p):
        l, u = lower(p[a][0]), upper(p[a][1])
        if u['I']: continue
        if l['op'] in ('fcand','fcor','fceq','fcget','fsand','fmand','fmor','fmeq','fsor','fseq','fcset','fsset','jr','jalr','bal','xgkick','xtop','xitop','rsqrt','mfp','waitp'): print(hex(a), l['op'], {k: l[k] for k in ('ft', 'fs', 'imm24', 'imm11')})
