#pragma once
#include "common.h"
struct IOP { u32 r[32]; u32 hi,lo; u64 steps; };
typedef void (*IOPFunc)(IOP*,u32); struct IOPEntry { u32 addr; IOPFunc fn; }; struct IOPModule { const char* name; u32 base,entry; };
extern u8 iop_ram[]; constexpr u32 IOP_MASK=0x1fffff;
#define R(n) c->r[n]
u32 iop_io_r(u32 a,int sz); void iop_io_w(u32 a,u32 v,int sz);
INL bool iop_isio(u32 a){ return (a&0x1fffffff)>=0x1f000000; }
INL u32 iop_r8(u32 a){ return UNLIKELY(iop_isio(a))?iop_io_r(a,1):iop_ram[a&IOP_MASK]; }
INL u32 iop_r16(u32 a){ if(UNLIKELY(iop_isio(a))) return iop_io_r(a,2); u16 v; memcpy(&v,iop_ram+(a&IOP_MASK),2); return v; }
INL u32 iop_r32(u32 a){ if(UNLIKELY(iop_isio(a))) return iop_io_r(a,4); u32 v; memcpy(&v,iop_ram+(a&IOP_MASK),4); return v; }
INL void iop_w8(u32 a,u32 v){ if(UNLIKELY(iop_isio(a))) iop_io_w(a,v&0xff,1); else iop_ram[a&IOP_MASK]=(u8)v; }
INL void iop_w16(u32 a,u32 v){ if(UNLIKELY(iop_isio(a))) iop_io_w(a,v&0xffff,2); else { u16 t=(u16)v; memcpy(iop_ram+(a&IOP_MASK),&t,2); } }
INL void iop_w32(u32 a,u32 v){ if(UNLIKELY(iop_isio(a))) iop_io_w(a,v,4); else memcpy(iop_ram+(a&IOP_MASK),&v,4); }
INL void iop_lwl(IOP* c,int t,u32 a){ u32 s=(a&3)*8,m=iop_r32(a&~3u); if(t) R(t)=(R(t)&(0x00ffffffu>>s))|(m<<(24-s)); }
INL void iop_lwr(IOP* c,int t,u32 a){ u32 s=(a&3)*8,m=iop_r32(a&~3u); if(t) R(t)=(s?R(t)&(0xffffff00u<<(24-s)):0)|(m>>s); }
INL void iop_swl(IOP* c,int t,u32 a){ u32 s=(a&3)*8,m=iop_r32(a&~3u); iop_w32(a&~3u,(R(t)>>(24-s))|(s==24?0:m&(0xffffff00u<<s))); }
INL void iop_swr(IOP* c,int t,u32 a){ u32 s=(a&3)*8,m=iop_r32(a&~3u); iop_w32(a&~3u,(R(t)<<s)|(s?m&(0xffffffffu>>(32-s)):0)); }
INL void iop_mult(IOP* c,u32 a,u32 b){ s64 v=(s64)(s32)a*(s32)b; c->lo=(u32)v; c->hi=(u32)((u64)v>>32); }
INL void iop_multu(IOP* c,u32 a,u32 b){ u64 v=(u64)a*b; c->lo=(u32)v; c->hi=(u32)(v>>32); }
INL void iop_div(IOP* c,u32 a,u32 b){ s32 x=(s32)a,y=(s32)b; if(!y){ c->lo=x<0?1:~0u; c->hi=a; } else if(a==0x80000000u&&y==-1){ c->lo=a; c->hi=0; } else { c->lo=(u32)(x/y); c->hi=(u32)(x%y); } }
INL void iop_divu(IOP* c,u32 a,u32 b){ if(!b){ c->lo=~0u; c->hi=a; } else { c->lo=a/b; c->hi=a%b; } }
void iop_call(IOP*,u32); [[noreturn]] void iop_trap(IOP*,u32);
#define NL(l) void iop_native_##l(IOP*,int);
NL(cdvdman) NL(intrman) NL(ioman) NL(loadcore) NL(sifcmd) NL(sifman) NL(stdio) NL(sysclib) NL(sysmem) NL(thbase) NL(thevent) NL(thsemap) NL(timrman)
#undef NL
