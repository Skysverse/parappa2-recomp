#pragma once
// Support for the recompiled VU1 program: architectural state, and flag/Q/P pipelines on a cycle counter.
#include "vu_ops.h"
extern u8 vu1_mem[0x4000+64]; extern u32 vu1_top,vu1_itop; void vu1_xgkick(u32 addr,u32 cycle);
struct VU1State { __m128 vf[32],acc; u16 vi[16]; float q,p,i; u32 r,clip,mac,st,pc,cycles; }; extern VU1State vu1s;
struct Pipe { u32 v[4]; u32 t[4]; int n; u32 cur; };
INL void ppush(Pipe& p,u32 v,u32 cy){ int k=p.n++&3; p.v[k]=v; p.t[k]=cy+4; }
INL u32 pread(const Pipe& p,u32 cy){ for(int k=1;k<=4;k++){ int i=(p.n-k)&3; if(p.n>=k&&p.t[i]<=cy) return p.v[i]; } return p.cur; }
INL u32 pspill(const Pipe& p){ return p.n?p.v[(p.n-1)&3]:p.cur; }
INL float vu_esin(float x){ float a=vu_c1(x),b=a*a; return vu_c1(a*(1.0f+b*(-0.166666567325592f+b*(0.008333025500178f+b*(-0.000198074136279f+b*0.000002601886990f))))); }
INL float vu_eexp(float x){ float a=vu_c1(x); float s=1.0f+a*(0.249998688697815f+a*(0.031257584691048f+a*(0.002591371303424f+a*(0.000171562001924f+a*(0.000005430199963f+a*0.000000690600018f))))); s=vu_c1(s*s); s=vu_c1(s*s); return vu_c1(1.0f/s); }
INL float vu_erleng(__m128 v){ alignas(16) float f[4]; _mm_store_ps(f,vu_clamp(v)); float s=vu_c1(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]); if(s==0) return vu_f(0x7f7fffffu); return vu_c1(1.0f/_mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(s)))); }
#define LANE(v,k) ((u32)_mm_extract_epi32(_mm_castps_si128(v),k))
#define LQ(a) _mm_load_ps((float*)(vu1_mem+(((a)&0x3ff)<<4)))
template<int M> INL void SQ(u32 a,__m128 v){ float* p=(float*)(vu1_mem+((a&0x3ff)<<4)); if constexpr(M==15) _mm_store_ps(p,v); else _mm_store_ps(p,_mm_blend_ps(_mm_load_ps(p),v,M)); }
INL u16 MW(u32 a,int l){ u32 v; memcpy(&v,vu1_mem+((a&0x3ff)<<4)+l*4,4); return (u16)v; }
INL void ISW(u32 a,int m,u16 v){ u32 x=v; for(int l=0;l<4;l++) if(m>>l&1) memcpy(vu1_mem+((a&0x3ff)<<4)+l*4,&x,4); }
#define VFL(n) __m128 vf##n=vu1s.vf[n];
#define VFS(n) vu1s.vf[n]=vf##n;
#define VIL(n) u16 vi##n=vu1s.vi[n]; (void)vi##n;
#define VIS(n) vu1s.vi[n]=vi##n;
#define E32(M) M(1) M(2) M(3) M(4) M(5) M(6) M(7) M(8) M(9) M(10) M(11) M(12) M(13) M(14) M(15) M(16) M(17) M(18) M(19) M(20) M(21) M(22) M(23) M(24) M(25) M(26) M(27) M(28) M(29) M(30) M(31)
#define E16(M) M(1) M(2) M(3) M(4) M(5) M(6) M(7) M(8) M(9) M(10) M(11) M(12) M(13) M(14) M(15)
#define VU1_ENTER() const __m128 vf0=_mm_setr_ps(0,0,0,1); const u16 vi0=0; (void)vi0; E32(VFL) E16(VIL) __m128 acc=vu1s.acc; float q=vu1s.q,p=vu1s.p,qn=q,pn=p,I=vu1s.i; u32 qt=0,pt=0,cy=0,r=vu1s.r,st=vu1s.st; Pipe mp={},cp={}; mp.cur=vu1s.mac; cp.cur=vu1s.clip; u32 clipnow=vu1s.clip; int kick=-1; u32 kickcy=0
#define VU1_LEAVE() E32(VFS) E16(VIS) vu1s.acc=acc; vu1s.q=qn; vu1s.p=pn; vu1s.i=I; vu1s.r=r; vu1s.st=st; vu1s.mac=pspill(mp); vu1s.clip=clipnow; vu1s.pc=pc; vu1s.cycles=cy; if(kick>=0) vu1_xgkick((u32)kick,kickcy)
#define RQ() (cy>=qt?(q=qn):q)
#define RP() (cy>=pt?(p=pn):p)
#define SETQ(v,l) do{ if(cy<qt) cy=qt; q=qn; qn=(v); qt=cy+(l); }while(0)
#define SETP(v,l) do{ if(cy<pt) cy=pt; p=pn; pn=(v); pt=cy+(l); }while(0)
#define WAITQ() do{ if(cy<qt) cy=qt; q=qn; }while(0)
#define WAITP() do{ if(cy<pt) cy=pt; p=pn; }while(0)
#define MAC(v) ppush(mp,(v),cy)
extern int dbg_vu; // debug switch, see PR2_DBG
#define RMAC() (UNLIKELY(dbg_vu&1)?0u:pread(mp,cy))
#define CLIP(a,b) do{ clipnow=((clipnow<<6)|vu_clipbits(a,b))&0xffffffu; ppush(cp,clipnow,cy); }while(0)
#define FCSET(v) do{ clipnow=(v); ppush(cp,clipnow,cy); }while(0)
#define RCLIP() (UNLIKELY(dbg_vu&2)?0u:pread(cp,cy))
// XGKICK starts its transfer a little after the instruction, and programs rely on that to finish the packet in the next
// instruction. A pending kick is sent at the next kick or when the program ends.
#define KICK(a) do{ if(kick>=0) vu1_xgkick((u32)kick,kickcy); kick=(a); kickcy=cy; }while(0)
#define RNEXT() do{ u32 x=((r>>4)&1)^((r>>22)&1); r=0x3f800000u|(((r<<1)^x)&0x7fffffu); }while(0)
