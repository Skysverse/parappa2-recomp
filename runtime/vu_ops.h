#pragma once
// Vector-unit lane semantics shared by VU0 macro mode and the recompiled VU1 program.
#include "common.h"
enum { FM_ADD, FM_SUB, FM_MUL, FM_MADD, FM_MSUB };
// Inputs and results with exponent 255 are ordinary large numbers on the VU: clamp them to +/-FLT_MAX.
INL __m128 vu_clamp(__m128 v){ const __m128i mx=_mm_set1_epi32(0x7f7fffff); __m128i i=_mm_castps_si128(v);
  __m128i sg=_mm_and_si128(i,_mm_set1_epi32((int)0x80000000)); __m128i ab=_mm_andnot_si128(_mm_set1_epi32((int)0x80000000),i);
  return _mm_castsi128_ps(_mm_or_si128(sg,_mm_min_epi32(ab,mx))); }
// With finite inputs a result can overflow to infinity but never become NaN, so two compares are enough.
INL __m128 vu_fin(__m128 v){ const __m128 m=_mm_castsi128_ps(_mm_set1_epi32(0x7f7fffff)); return _mm_min_ps(_mm_max_ps(v,_mm_xor_ps(m,_mm_set1_ps(-0.0f))),m); }
template<int OP,int CA,int CB> INL __m128 vu_fmacx(__m128 acc,__m128 a,__m128 b){ if constexpr(!CA) a=vu_clamp(a); if constexpr(!CB) b=vu_clamp(b);       // CA/CB: operand is known to be finite already; acc always is
  if constexpr(OP==0) return vu_fin(_mm_add_ps(a,b)); else if constexpr(OP==1) return vu_fin(_mm_sub_ps(a,b)); else { __m128 p=vu_fin(_mm_mul_ps(a,b)); if constexpr(OP==2) return p; else if constexpr(OP==3) return vu_fin(_mm_add_ps(acc,p)); else return vu_fin(_mm_sub_ps(acc,p)); } }
INL __m128 vu_add(__m128 a,__m128 b){ return vu_clamp(_mm_add_ps(vu_clamp(a),vu_clamp(b))); }
INL __m128 vu_sub(__m128 a,__m128 b){ return vu_clamp(_mm_sub_ps(vu_clamp(a),vu_clamp(b))); }
INL __m128 vu_mul(__m128 a,__m128 b){ return vu_clamp(_mm_mul_ps(vu_clamp(a),vu_clamp(b))); }
template<int OP> INL __m128 vu_fmac(__m128 acc,__m128 a,__m128 b){
  if constexpr(OP==FM_ADD) return vu_add(a,b); else if constexpr(OP==FM_SUB) return vu_sub(a,b); else if constexpr(OP==FM_MUL) return vu_mul(a,b);
  else if constexpr(OP==FM_MADD) return vu_add(acc,vu_mul(a,b)); else return vu_sub(acc,vu_mul(a,b)); }
template<int M> INL void vu_wr(__m128& d,__m128 v){ if constexpr(M==15) d=v; else d=_mm_blend_ps(d,v,M); }
// VU max/min compare the bit patterns as sign-magnitude integers
INL __m128i vu_smkey(__m128 v){ __m128i i=_mm_castps_si128(v); return _mm_xor_si128(i,_mm_srli_epi32(_mm_srai_epi32(i,31),1)); }
INL __m128 vu_max(__m128 a,__m128 b){ __m128 g=_mm_castsi128_ps(_mm_cmpgt_epi32(vu_smkey(a),vu_smkey(b))); return _mm_blendv_ps(b,a,g); }
INL __m128 vu_mini(__m128 a,__m128 b){ __m128 g=_mm_castsi128_ps(_mm_cmpgt_epi32(vu_smkey(a),vu_smkey(b))); return _mm_blendv_ps(a,b,g); }
INL __m128 vu_abs(__m128 a){ return _mm_and_ps(a,_mm_castsi128_ps(_mm_set1_epi32(0x7fffffff))); }
INL __m128 vu_itof(__m128 v,int n){ return _mm_mul_ps(_mm_cvtepi32_ps(_mm_castps_si128(v)),_mm_set1_ps(1.0f/(float)(1<<n))); }
INL __m128 vu_ftoi(__m128 v,int n){ __m128 s=_mm_mul_ps(vu_clamp(v),_mm_set1_ps((float)(1<<n)));
  __m128i r=_mm_cvttps_epi32(s); __m128i big=_mm_castps_si128(_mm_cmpge_ps(s,_mm_set1_ps(2147483648.0f)));   // positive overflow saturates
  return _mm_castsi128_ps(_mm_blendv_epi8(r,_mm_set1_epi32(0x7fffffff),big)); }
// MAC flags: bits 3..0 = zero x,y,z,w; bits 7..4 = sign x,y,z,w
INL u32 vu_rev4(u32 v){ return ((v&1)<<3)|((v&2)<<1)|((v&4)>>1)|((v&8)>>3); }
INL u32 vu_macflags(__m128 v,int m){ u32 s=_mm_movemask_ps(v)&m; u32 z=_mm_movemask_ps(_mm_cmpeq_ps(v,_mm_setzero_ps()))&m; return vu_rev4(z)|(vu_rev4(s)<<4); }
INL u32 vu_clipbits(__m128 s,__m128 t){ __m128 w=vu_abs(vu_clamp(_mm_shuffle_ps(t,t,0xff))); __m128 v=vu_clamp(s);
  u32 g=_mm_movemask_ps(_mm_cmpgt_ps(v,w)),l=_mm_movemask_ps(_mm_cmplt_ps(v,_mm_xor_ps(w,_mm_set1_ps(-0.0f))));
  return (g&1)|((l&1)<<1)|((g&2)<<1)|((l&2)<<2)|((g&4)<<2)|((l&4)<<3); }
INL u32 vu_b(float v){ u32 i; memcpy(&i,&v,4); return i; }
INL float vu_f(u32 i){ float v; memcpy(&v,&i,4); return v; }
INL float vu_c1(float v){ u32 i=vu_b(v); return (i&0x7f800000u)==0x7f800000u?vu_f((i&0x80000000u)|0x7f7fffffu):v; }
// Status bits: 0x10 invalid, 0x20 divide by zero, with sticky copies at 0x400 and 0x800
INL float vu_div1(float a,float b,u32* st){ *st&=~0x30u; if(!(vu_b(b)&0x7f800000u)){ *st|=(vu_b(a)&0x7f800000u)?0x820u:0x410u; return vu_f(((vu_b(a)^vu_b(b))&0x80000000u)|0x7f7fffffu); } return vu_c1(vu_c1(a)/vu_c1(b)); }
INL float vu_sqrt1(float b,u32* st){ *st&=~0x30u; if((vu_b(b)>>31)&&(vu_b(b)&0x7f800000u)) *st|=0x410u; return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(vu_c1(vu_f(vu_b(b)&0x7fffffffu))))); }
INL float vu_rsqrt1(float a,float b,u32* st){ *st&=~0x30u; if(!(vu_b(b)&0x7f800000u)){ *st|=(vu_b(a)&0x7f800000u)?0x820u:0x410u; return vu_f(((vu_b(a)^vu_b(b))&0x80000000u)|0x7f7fffffu); }
  if(vu_b(b)>>31) *st|=0x410u; return vu_c1(vu_c1(a)/_mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(vu_c1(vu_f(vu_b(b)&0x7fffffffu)))))); }
