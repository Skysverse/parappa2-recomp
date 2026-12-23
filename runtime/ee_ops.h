#pragma once
// CPU state and instruction semantics used by the generated EE code.
// Guest threads run with MXCSR = round-toward-zero, FTZ, DAZ, which is how the EE FPU and VUs behave.
#include "common.h"

union alignas(16) R128 {
  u64 d[2]; s64 sd[2]; u32 w[4]; s32 sw[4]; u16 h[8]; s16 sh[8]; u8 b[16]; float f[4];
  __m128i m; __m128 m128;
};
struct EE {
  R128 r[32];
  R128 hi, lo;
  R128 vf[32], vacc, vdummy;      // VU0 registers used through macro mode
  union { float f[32]; u32 fi[32]; };
  union { float facc; u32 facci; };
  u32 fcr31, sa;
  s32 cyc;                        // cycles left until the next scheduled event
  float vq, vI; u32 vr;
  u16 vi[16];
  u32 vstatus, vmac, vclip, vfbrst, vcmsar0;
  u32 cop0[32];
};
typedef void (*EEFunc)(EE*,u32);
struct EEEntry { u32 addr; EEFunc fn; };

#define U64(n) c->r[n].d[0]
#define S64(n) c->r[n].sd[0]
#define U32(n) c->r[n].w[0]
#define S32(n) c->r[n].sw[0]
#define F(n) c->f[n]
#define FI(n) c->fi[n]

// ---- memory: a fixed host window holding the whole 32-bit guest space, with RAM mirrors mapped in
constexpr u64 EE_BASE=0x1000000000ull;
INL u8* eep(u32 a){ return (u8*)(EE_BASE+a); }
INL bool is_io(u32 a){ return (a>>28)==1; }
u8 io_r8(EE*,u32); u16 io_r16(EE*,u32); u32 io_r32(EE*,u32); u64 io_r64(EE*,u32); __m128i io_r128(EE*,u32);
void io_w8(EE*,u32,u32); void io_w16(EE*,u32,u32); void io_w32(EE*,u32,u32); void io_w64(EE*,u32,u64); void io_w128(EE*,u32,__m128i);
#define LD(n,T) INL T r##n(EE* c,u32 a){ if(UNLIKELY(is_io(a))) return io_r##n(c,a); T v; memcpy(&v,eep(a),sizeof v); return v; }
LD(8,u8) LD(16,u16) LD(32,u32) LD(64,u64)
#undef LD
INL __m128i r128(EE* c,u32 a){ a&=~15u; if(UNLIKELY(is_io(a))) return io_r128(c,a); return _mm_load_si128((__m128i*)eep(a)); }
#define ST(n,T,V) INL void w##n(EE* c,u32 a,V v){ if(UNLIKELY(is_io(a))){ io_w##n(c,a,v); return; } T t=(T)v; memcpy(eep(a),&t,sizeof t); }
ST(8,u8,u32) ST(16,u16,u32) ST(32,u32,u32) ST(64,u64,u64)
#undef ST
INL void w128(EE* c,u32 a,__m128i v){ a&=~15u; if(UNLIKELY(is_io(a))){ io_w128(c,a,v); return; } _mm_store_si128((__m128i*)eep(a),v); }

// ---- control flow
void ee_event(EE*);                       // timers, DMA completion, interrupts, thread preemption
EEFunc ee_lookup(EE*,u32 target,u32 from);
[[noreturn]] void ee_trap(EE*,u32 pc,const char* what);
void ee_syscall(EE*,u32 pc); void ee_trace_printf(EE*);
u32 ee_mfc0(EE*,u32); void ee_mtc0(EE*,u32,u32); void ee_ei(EE*); void ee_di(EE*); bool ee_cpcond0(EE*);
#define ENTER(c) do{ if(UNLIKELY(c->cyc<0)) ee_event(c); (void)entry; }while(0)
#define BACK(c) do{ if(UNLIKELY(c->cyc<0)) ee_event(c); }while(0)
#define TAIL(x) [[clang::musttail]] return x
#define CALL(c,t,pc) ee_lookup(c,t,pc)(c,t)
#define TAILDYN(c,t,pc) { EEFunc fn_=ee_lookup(c,t,pc); [[clang::musttail]] return fn_(c,t); }

// ---- integer multiply/divide
INL void op_mult(EE* c,int k,u32 a,u32 b){ s64 v=(s64)(s32)a*(s32)b; c->lo.sd[k]=(s32)v; c->hi.sd[k]=(s32)(v>>32); }
INL void op_multu(EE* c,int k,u32 a,u32 b){ u64 v=(u64)a*b; c->lo.sd[k]=(s32)v; c->hi.sd[k]=(s32)(v>>32); }
INL void op_madd(EE* c,int k,u32 a,u32 b){ s64 v=(s64)(((u64)c->hi.w[k*2]<<32)|c->lo.w[k*2])+(s64)(s32)a*(s32)b; c->lo.sd[k]=(s32)v; c->hi.sd[k]=(s32)(v>>32); }
INL void op_maddu(EE* c,int k,u32 a,u32 b){ u64 v=(((u64)c->hi.w[k*2]<<32)|c->lo.w[k*2])+(u64)a*b; c->lo.sd[k]=(s32)v; c->hi.sd[k]=(s32)(v>>32); }
INL void op_div(EE* c,int k,u32 a,u32 b){ s32 x=(s32)a,y=(s32)b;
  if(y==0){ c->lo.sd[k]=x<0?1:-1; c->hi.sd[k]=x; } else if(a==0x80000000u&&y==-1){ c->lo.sd[k]=x; c->hi.sd[k]=0; }
  else { c->lo.sd[k]=x/y; c->hi.sd[k]=x%y; } }
INL void op_divu(EE* c,int k,u32 a,u32 b){ if(!b){ c->lo.sd[k]=-1; c->hi.sd[k]=(s32)a; } else { c->lo.sd[k]=(s32)(a/b); c->hi.sd[k]=(s32)(a%b); } }

// ---- unaligned access (little-endian)
INL void op_lwl(EE* c,int t,u32 a){ u32 s=(a&3)*8,m=r32(c,a&~3u); U64(t)=(s64)(s32)((U32(t)&(0x00ffffffu>>s))|(m<<(24-s))); }
INL void op_lwr(EE* c,int t,u32 a){ u32 s=(a&3)*8,m=r32(c,a&~3u); if(!s) U64(t)=(s64)(s32)m; else U32(t)=(U32(t)&(0xffffff00u<<(24-s)))|(m>>s); }
INL void op_swl(EE* c,int t,u32 a){ u32 s=(a&3)*8,m=r32(c,a&~3u); w32(c,a&~3u,(U32(t)>>(24-s))|(s==24?0:m&(0xffffff00u<<s))); }
INL void op_swr(EE* c,int t,u32 a){ u32 s=(a&3)*8,m=r32(c,a&~3u); w32(c,a&~3u,(U32(t)<<s)|(s?m&(0xffffffffu>>(32-s)):0)); }
INL void op_ldl(EE* c,int t,u32 a){ u32 s=(a&7)*8; u64 m=r64(c,a&~7u); U64(t)=(s==56?0:U64(t)&(0x00ffffffffffffffull>>s))|(m<<(56-s)); }
INL void op_ldr(EE* c,int t,u32 a){ u32 s=(a&7)*8; u64 m=r64(c,a&~7u); U64(t)=(s?U64(t)&(~0ull<<(64-s)):0)|(m>>s); }
INL void op_sdl(EE* c,int t,u32 a){ u32 s=(a&7)*8; u64 m=r64(c,a&~7u); w64(c,a&~7u,(U64(t)>>(56-s))|(s==56?0:m&(0xffffffffffffff00ull<<s))); }
INL void op_sdr(EE* c,int t,u32 a){ u32 s=(a&7)*8; u64 m=r64(c,a&~7u); w64(c,a&~7u,(U64(t)<<s)|(s?m&(~0ull>>(64-s)):0)); }

// ---- FPU. The EE has no infinities or NaNs: exponent 255 is just a large number, so clamp to FLT_MAX.
INL u32 fbits(float v){ u32 i; memcpy(&i,&v,4); return i; }
INL float ffrom(u32 i){ float v; memcpy(&v,&i,4); return v; }
INL float fc(float v){ u32 i=fbits(v); if(UNLIKELY((i&0x7f800000u)==0x7f800000u)) return ffrom((i&0x80000000u)|0x7f7fffffu); return v; }
INL float fadd(float a,float b){ return fc(fc(a)+fc(b)); }
INL float fsub(float a,float b){ return fc(fc(a)-fc(b)); }
INL float fmul(float a,float b){ return fc(fc(a)*fc(b)); }
INL float fmaxs(float a,float b){ s32 x=(s32)fbits(a),y=(s32)fbits(b); return ffrom((x<0&&y<0)?(x<y?x:y):(x>y?x:y)); }
INL float fmins(float a,float b){ s32 x=(s32)fbits(a),y=(s32)fbits(b); return ffrom((x<0&&y<0)?(x>y?x:y):(x<y?x:y)); }
INL float sqrt1(float v){ return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
INL float fdiv(EE* c,float a,float b){
  c->fcr31&=~0x30000u;
  if(!(fbits(b)&0x7f800000u)){ c->fcr31|=(fbits(a)&0x7f800000u)?0x10020u:0x20040u; return ffrom(((fbits(a)^fbits(b))&0x80000000u)|0x7f7fffffu); }
  return fc(fc(a)/fc(b)); }
INL float fsqrts(EE* c,float v){ c->fcr31&=~0x30000u; if(!(fbits(v)&0x7f800000u)) return ffrom(fbits(v)&0x80000000u);
  if(fbits(v)>>31) c->fcr31|=0x20040u; return sqrt1(fc(ffrom(fbits(v)&0x7fffffffu))); }
INL float frsqrt(EE* c,float a,float b){ c->fcr31&=~0x30000u;
  if(!(fbits(b)&0x7f800000u)){ c->fcr31|=0x10020u; return ffrom(((fbits(a)^fbits(b))&0x80000000u)|0x7f7fffffu); }
  if(fbits(b)>>31) c->fcr31|=0x20040u; return fc(fc(a)/sqrt1(fc(ffrom(fbits(b)&0x7fffffffu)))); }
INL u32 fcvtw(u32 i){ if((i&0x7f800000u)<=0x4e800000u) return (u32)_mm_cvttss_si32(_mm_set_ss(ffrom(i))); return (i>>31)?0x80000000u:0x7fffffffu; }
INL void fcond(EE* c,bool b){ c->fcr31=(c->fcr31&~0x800000u)|(b?0x800000u:0); }

// ---- MMI: s = rs, t = rt
#define MM INL __m128i
MM mmi_paddh(__m128i s,__m128i t){ return _mm_add_epi16(s,t); }
MM mmi_paddw(__m128i s,__m128i t){ return _mm_add_epi32(s,t); }
MM mmi_psubw(__m128i s,__m128i t){ return _mm_sub_epi32(s,t); }
MM mmi_psubb(__m128i s,__m128i t){ return _mm_sub_epi8(s,t); }
MM mmi_pcgth(__m128i s,__m128i t){ return _mm_cmpgt_epi16(s,t); }
MM mmi_pmaxh(__m128i s,__m128i t){ return _mm_max_epi16(s,t); }
MM mmi_pminh(__m128i s,__m128i t){ return _mm_min_epi16(s,t); }
MM mmi_pmaxw(__m128i s,__m128i t){ return _mm_max_epi32(s,t); }
MM mmi_pminw(__m128i s,__m128i t){ return _mm_min_epi32(s,t); }
MM mmi_pand(__m128i s,__m128i t){ return _mm_and_si128(s,t); }
MM mmi_por(__m128i s,__m128i t){ return _mm_or_si128(s,t); }
MM mmi_pxor(__m128i s,__m128i t){ return _mm_xor_si128(s,t); }
MM mmi_pnor(__m128i s,__m128i t){ return _mm_xor_si128(_mm_or_si128(s,t),_mm_set1_epi32(-1)); }
MM mmi_pextlb(__m128i s,__m128i t){ return _mm_unpacklo_epi8(t,s); }
MM mmi_pextub(__m128i s,__m128i t){ return _mm_unpackhi_epi8(t,s); }
MM mmi_pextlh(__m128i s,__m128i t){ return _mm_unpacklo_epi16(t,s); }
MM mmi_pextlw(__m128i s,__m128i t){ return _mm_unpacklo_epi32(t,s); }
MM mmi_pextuw(__m128i s,__m128i t){ return _mm_unpackhi_epi32(t,s); }
MM mmi_pcpyld(__m128i s,__m128i t){ return _mm_unpacklo_epi64(t,s); }
MM mmi_pcpyud(__m128i s,__m128i t){ return _mm_unpackhi_epi64(s,t); }
MM mmi_ppacb(__m128i s,__m128i t){ const __m128i k=_mm_set1_epi16(0xff); return _mm_packus_epi16(_mm_and_si128(t,k),_mm_and_si128(s,k)); }
MM mmi_ppach(__m128i s,__m128i t){ const __m128i k=_mm_setr_epi8(0,1,4,5,8,9,12,13,0,1,4,5,8,9,12,13); return _mm_unpacklo_epi64(_mm_shuffle_epi8(t,k),_mm_shuffle_epi8(s,k)); }
MM mmi_ppacw(__m128i s,__m128i t){ return _mm_unpacklo_epi64(_mm_shuffle_epi32(t,0x88),_mm_shuffle_epi32(s,0x88)); }
MM mmi_psllh(__m128i t,int n){ return _mm_slli_epi16(t,n&15); }
MM mmi_psrlh(__m128i t,int n){ return _mm_srli_epi16(t,n&15); }
MM mmi_psrah(__m128i t,int n){ return _mm_srai_epi16(t,n&15); }
MM mmi_psllw(__m128i t,int n){ return _mm_slli_epi32(t,n); }
MM mmi_psrlw(__m128i t,int n){ return _mm_srli_epi32(t,n); }
MM mmi_prot3w(__m128i t){ return _mm_shuffle_epi32(t,_MM_SHUFFLE(3,0,2,1)); }
MM mmi_pexew(__m128i t){ return _mm_shuffle_epi32(t,_MM_SHUFFLE(3,0,1,2)); }
MM mmi_pcpyh(__m128i t){ return _mm_shufflehi_epi16(_mm_shufflelo_epi16(t,0),0); }
MM mmi_pext5(__m128i t){ auto f=[&](int m,int s){ return _mm_slli_epi32(_mm_and_si128(t,_mm_set1_epi32(m)),s); };
  return _mm_or_si128(_mm_or_si128(f(0x1f,3),f(0x3e0,6)),_mm_or_si128(f(0x7c00,9),f(0x8000,16))); }
MM mmi_ppac5(__m128i t){ auto f=[&](int s,int m){ return _mm_and_si128(_mm_srli_epi32(t,s),_mm_set1_epi32(m)); };
  return _mm_or_si128(_mm_or_si128(f(3,0x1f),f(6,0x3e0)),_mm_or_si128(f(9,0x7c00),f(16,0x8000))); }
INL __m128i mmi_qfsrv(__m128i s,__m128i t,u32 sa){ alignas(16) u8 b[32]; _mm_store_si128((__m128i*)b,t); _mm_store_si128((__m128i*)(b+16),s); return _mm_loadu_si128((__m128i*)(b+(sa&15))); }
INL void mmi_phmadh(EE* c,int d,int s,int t){ const R128 a=c->r[s],b=c->r[t]; R128 v;
  for(int i=0;i<4;i++) v.sw[i]=(s32)a.sh[i*2+1]*b.sh[i*2+1]+(s32)a.sh[i*2]*b.sh[i*2];
  c->lo.w[0]=v.w[0]; c->hi.w[0]=v.w[1]; c->lo.w[2]=v.w[2]; c->hi.w[2]=v.w[3]; if(d) c->r[d]=v; }
#undef MM

// ---- VU0 macro mode (the lane helpers are shared with the VU1 code)
#include "vu_ops.h"
INL void vu0_flags(EE* c,__m128 v,int m){ u32 mf=vu_macflags(v,m); c->vmac=mf; u32 z=(mf&0xf)!=0,s=(mf&0xf0)!=0;
  c->vstatus=(c->vstatus&~0xfu)|z|(s<<1); c->vstatus|=(z|(s<<1))<<6; }
template<int M,int OP> INL void vu0_fmac(EE* c,__m128& d,__m128 a,__m128 b){ __m128 v=vu_fmac<OP>(c->vacc.m128,a,b); vu0_flags(c,v,M); vu_wr<M>(d,v); }
INL void vu0_opmula(EE* c,__m128 a,__m128 b){ __m128 v=vu_mul(_mm_shuffle_ps(a,a,_MM_SHUFFLE(3,0,2,1)),_mm_shuffle_ps(b,b,_MM_SHUFFLE(3,1,0,2))); vu0_flags(c,v,7); vu_wr<7>(c->vacc.m128,v); }
INL void vu0_opmsub(EE* c,int d,__m128 a,__m128 b){ __m128 v=vu_sub(c->vacc.m128,vu_mul(_mm_shuffle_ps(a,a,_MM_SHUFFLE(3,0,2,1)),_mm_shuffle_ps(b,b,_MM_SHUFFLE(3,1,0,2)))); vu0_flags(c,v,7); if(d) vu_wr<7>(c->vf[d].m128,v); }
INL void vu0_clip(EE* c,__m128 s,__m128 t){ c->vclip=((c->vclip<<6)|vu_clipbits(s,t))&0xffffff; }
INL void vu0_div(EE* c,float a,float b){ c->vq=vu_div1(a,b,&c->vstatus); }
INL void vu0_sqrt(EE* c,float,float b){ c->vq=vu_sqrt1(b,&c->vstatus); }
INL void vu0_rsqrt(EE* c,float a,float b){ c->vq=vu_rsqrt1(a,b,&c->vstatus); }
INL void vu0_rnext(EE* c){ u32 r=c->vr; u32 x=((r>>4)&1)^((r>>22)&1); c->vr=0x3f800000u|(((r<<1)^x)&0x7fffffu); }
u32 vu0_cfc(EE*,u32); void vu0_ctc(EE*,u32,u32);
