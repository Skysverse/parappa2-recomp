"""R5900 (PS2 EE) instruction decoder. decode(word) -> mnemonic, or None if unknown."""
SPECIAL = {0:'sll',2:'srl',3:'sra',4:'sllv',6:'srlv',7:'srav',8:'jr',9:'jalr',10:'movz',11:'movn',12:'syscall',13:'break',15:'sync',
 16:'mfhi',17:'mthi',18:'mflo',19:'mtlo',20:'dsllv',22:'dsrlv',23:'dsrav',24:'mult',25:'multu',26:'div',27:'divu',
 32:'add',33:'addu',34:'sub',35:'subu',36:'and',37:'or',38:'xor',39:'nor',40:'mfsa',41:'mtsa',42:'slt',43:'sltu',
 44:'dadd',45:'daddu',46:'dsub',47:'dsubu',48:'tge',49:'tgeu',50:'tlt',51:'tltu',52:'teq',54:'tne',
 56:'dsll',58:'dsrl',59:'dsra',60:'dsll32',62:'dsrl32',63:'dsra32'}
REGIMM = {0:'bltz',1:'bgez',2:'bltzl',3:'bgezl',16:'bltzal',17:'bgezal',18:'bltzall',19:'bgezall',24:'mtsab',25:'mtsah'}
OPS = {2:'j',3:'jal',4:'beq',5:'bne',6:'blez',7:'bgtz',8:'addi',9:'addiu',10:'slti',11:'sltiu',12:'andi',13:'ori',14:'xori',15:'lui',
 20:'beql',21:'bnel',22:'blezl',23:'bgtzl',24:'daddi',25:'daddiu',26:'ldl',27:'ldr',30:'lq',31:'sq',32:'lb',33:'lh',34:'lwl',35:'lw',
 36:'lbu',37:'lhu',38:'lwr',39:'lwu',40:'sb',41:'sh',42:'swl',43:'sw',44:'sdl',45:'sdr',46:'swr',47:'cache',49:'lwc1',51:'pref',
 54:'lqc2',55:'ld',57:'swc1',62:'sqc2',63:'sd'}
MMI = {0:'madd',1:'maddu',4:'plzcw',16:'mfhi1',17:'mthi1',18:'mflo1',19:'mtlo1',24:'mult1',25:'multu1',26:'div1',27:'divu1',
 32:'madd1',33:'maddu1',48:'pmfhl',49:'pmthl',52:'psllh',54:'psrlh',55:'psrah',60:'psllw',62:'psrlw',63:'psraw'}
MMI0 = {0:'paddw',1:'psubw',2:'pcgtw',3:'pmaxw',4:'paddh',5:'psubh',6:'pcgth',7:'pmaxh',8:'paddb',9:'psubb',10:'pcgtb',
 16:'paddsw',17:'psubsw',18:'pextlw',19:'ppacw',20:'paddsh',21:'psubsh',22:'pextlh',23:'ppach',24:'paddsb',25:'psubsb',26:'pextlb',27:'ppacb',30:'pext5',31:'ppac5'}
MMI1 = {1:'pabsw',2:'pceqw',3:'pminw',4:'padsbh',5:'pabsh',6:'pceqh',7:'pminh',10:'pceqb',16:'padduw',17:'psubuw',18:'pextuw',
 20:'padduh',21:'psubuh',22:'pextuh',24:'paddub',25:'psubub',26:'pextub',27:'qfsrv'}
MMI2 = {0:'pmaddw',2:'psllvw',3:'psrlvw',4:'pmsubw',8:'pmfhi',9:'pmflo',10:'pinth',12:'pmultw',13:'pdivw',14:'pcpyld',16:'pmaddh',17:'phmadh',
 18:'pand',19:'pxor',20:'pmsubh',21:'phmsbh',26:'pexeh',27:'prevh',28:'pmulth',29:'pdivbw',30:'pexew',31:'prot3w'}
MMI3 = {0:'pmadduw',3:'psravw',8:'pmthi',9:'pmtlo',10:'pinteh',12:'pmultuw',13:'pdivuw',14:'pcpyud',18:'por',19:'pnor',26:'pexch',27:'pcpyh',30:'pexcw'}
FPU_S = {0:'add.s',1:'sub.s',2:'mul.s',3:'div.s',4:'sqrt.s',5:'abs.s',6:'mov.s',7:'neg.s',22:'rsqrt.s',24:'adda.s',25:'suba.s',26:'mula.s',
 28:'madd.s',29:'msub.s',30:'madda.s',31:'msuba.s',36:'cvt.w.s',40:'max.s',41:'min.s',48:'c.f.s',50:'c.eq.s',52:'c.lt.s',54:'c.le.s'}
BC = {0:'f',1:'t',2:'fl',3:'tl'}
# COP2 macro mode
V1 = {}
for i, b in enumerate('xyzw'):
    for base, n in ((0,'vadd'),(4,'vsub'),(8,'vmadd'),(12,'vmsub'),(16,'vmax'),(20,'vmini'),(24,'vmul')):
        V1[base + i] = n + b
V1.update({28:'vmulq',29:'vmaxi',30:'vmuli',31:'vminii',32:'vaddq',33:'vmaddq',34:'vaddi',35:'vmaddi',36:'vsubq',37:'vmsubq',38:'vsubi',39:'vmsubi',
 40:'vadd',41:'vmadd',42:'vmul',43:'vmax',44:'vsub',45:'vmsub',46:'vopmsub',47:'vmini',48:'viadd',49:'visub',50:'viaddi',52:'viand',53:'vior',56:'vcallms',57:'vcallmsr'})
V2 = {}
for i, b in enumerate('xyzw'):
    for base, n in ((0,'vadda'),(4,'vsuba'),(8,'vmadda'),(12,'vmsuba'),(24,'vmula')):
        V2[base + i] = n + b
V2.update({16:'vitof0',17:'vitof4',18:'vitof12',19:'vitof15',20:'vftoi0',21:'vftoi4',22:'vftoi12',23:'vftoi15',28:'vmulaq',29:'vabs',30:'vmulai',31:'vclipw',
 32:'vaddaq',33:'vmaddaq',34:'vaddai',35:'vmaddai',36:'vsubaq',37:'vmsubaq',38:'vsubai',39:'vmsubai',40:'vadda',41:'vmadda',42:'vmula',44:'vsuba',45:'vmsuba',46:'vopmula',47:'vnop',
 48:'vmove',49:'vmr32',52:'vlqi',53:'vsqi',54:'vlqd',55:'vsqd',56:'vdiv',57:'vsqrt',58:'vrsqrt',59:'vwaitq',60:'vmtir',61:'vmfir',62:'vilwr',63:'viswr',64:'vrnext',65:'vrget',66:'vrinit',67:'vrxor'})

def decode(w):
    op, fn, rs, rt, sa = w >> 26, w & 63, w >> 21 & 31, w >> 16 & 31, w >> 6 & 31
    if op == 0:
        return 'nop' if w == 0 else SPECIAL.get(fn)
    if op == 1:
        return REGIMM.get(rt)
    if op == 28:
        t = {8: MMI0, 9: MMI2, 40: MMI1, 41: MMI3}.get(fn)
        if t is not None:
            return t.get(sa)
        n = MMI.get(fn)
        if n == 'pmfhl':
            return 'pmfhl.' + ('lw', 'uw', 'slw', 'lh', 'sh')[sa] if sa < 5 else None
        return n
    if op == 16:
        if rs == 0: return 'mfc0'
        if rs == 4: return 'mtc0'
        if rs == 8: return 'bc0' + BC[rt] if rt in BC else None
        if rs == 16: return {1:'tlbr',2:'tlbwi',6:'tlbwr',8:'tlbp',24:'eret',56:'ei',57:'di'}.get(fn)
        return None
    if op == 17:
        if rs in (0, 2, 4, 6): return {0:'mfc1',2:'cfc1',4:'mtc1',6:'ctc1'}[rs]
        if rs == 8: return 'bc1' + BC[rt] if rt in BC else None
        if rs == 16: return FPU_S.get(fn)
        if rs == 20: return 'cvt.s.w' if fn == 32 else None
        return None
    if op == 18:
        if rs & 16:
            return V2.get((w >> 4 & 0x7c) | (w & 3)) if fn >= 60 else V1.get(fn)
        if rs in (1, 2, 5, 6): return {1:'qmfc2',2:'cfc2',5:'qmtc2',6:'ctc2'}[rs]
        if rs == 8: return 'bc2' + BC[rt] if rt in BC else None
        return None
    return OPS.get(op)
