// SPU2: 2 cores x 24 ADPCM voices, envelopes, reverb, and block (AutoDMA) input, producing 48 kHz stereo.
#include "spu2.h"
#include "sif.h"
#include "hw.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
extern u8 iop_ram[];
static s16 ram[0x100000]; static u16 regs[2][0x400/2]; u64 spu2_samples;
static s16 gauss[512];
struct Vol{ u16 reg; s32 v; int cnt; };
struct Voice{ Vol l,r; u16 pitch,adsr1,adsr2; u32 ssa,lsa,nax; s32 env; int phase; int ecnt; u32 pos; s16 h1,h2; s16 buf[31]; bool lsaset; s32 out; u8 flags; bool on; };
struct Core{ Voice v[24]; u32 kon,koff,pmon,non,mixl,mixel,mixr,mixer,endx; u16 mmix,attr; u32 irqa,tsa; Vol ml,mr; s16 evl,evr,avl,avr,bvl,bvr; u32 esa,eea; u32 ra[23]; s16 rc[8]; u32 rpos; u16 admas; int inpos; u32 madr,bcr,chcr; u32 left; bool dma,adma; bool full[2]; u64 dgen; s32 dl[40],dr[40]; int dp; s32 ul[40],ur[40]; u32 noise; int ncnt; } ; static Core C[2]; static u16 irqinfo;
static s16 sat(s32 v){ return (s16)std::clamp(v,-32768,32767); }
static void irqtest(u32 a){ for(int k=0;k<2;k++) if((C[k].attr&0x40)&&a==C[k].irqa&&!(irqinfo&(4<<k))){ irqinfo|=4<<k; iop_spu_irq(); } }
static s16 rd(u32 a){ a&=0xfffff; irqtest(a); return ram[a]; } static void wrr(u32 a,s16 v){ a&=0xfffff; irqtest(a); ram[a]=v; }
void spu2_reset(){ static bool g=false; if(!g){ g=true; double r[512]; const double pi=3.14159265358979323846; for(int n=0;n<512;n++){ double k=0.5+n,s=sin(pi*k*1.280/1024),t=(cos(pi*k*2/1023)-1)*0.5,u=(cos(pi*k*4/1023)-1)*0.08; r[511-n]=s*(t+u+1)/k; } for(int i=0;i<128;i++){ double s=r[i]+r[i+256]+r[511-i]+r[255-i]; double q=32640.0/s; for(int j:{i,i+256,511-i,255-i}) gauss[j]=(s16)lround(r[j]*q); } }
  memset(C,0,sizeof C); memset(regs,0,sizeof regs); memset(ram,0,sizeof ram); irqinfo=0; for(auto& c:C){ c.noise=1; for(auto& v:c.v) v.phase=4; } }
// ---- DMA
static void dma_finish(int k){ Core& c=C[k]; c.dma=false; c.adma=false; c.chcr&=~0x01000000u; c.madr+=0; iop_dma_irq(k); }
static void adma_fill(int k,int half){ Core& c=C[k]; if(!c.adma) return; c.full[half]=true; u32 b=0x2000+k*0x400+half*0x100; const s16* s=(const s16*)(iop_ram+(c.madr&0x1fffff)); { static FILE* f=getenv("PR2_PCM")?fopen("adma.pcm","wb"):nullptr; if(f&&k==1){ u32 h=(u32)spu2_samples; fwrite(&h,4,1,f); fwrite(s,1,0x400,f); fflush(f); } }   // test aid: every music block with its sample time
  memcpy(ram+b,s,0x200); memcpy(ram+b+0x200,s+0x100,0x200); c.madr+=0x400; c.left=c.left>0x400?c.left-0x400:0; if(!c.left) dma_finish(k); }
u32 spu2_dma_r32(int k,u32 r){ Core& c=C[k]; return r==0?c.madr:r==4?c.bcr:c.chcr; }
void spu2_dma_w32(int k,u32 r,u32 v){ Core& c=C[k]; if(r==0){ c.madr=v&0xffffff; return; } if(r==4){ c.bcr=v; return; } bool was=c.chcr&0x01000000; c.chcr=v; c.dgen++; if(!(v&0x01000000)){ c.dma=c.adma=false; return; } if(was&&c.dma) return;
  u32 bytes=(c.bcr&0xffff)*(c.bcr>>16)*4; c.left=bytes; c.dma=true;
  if(c.admas&(k+1)){ c.adma=true; int h=c.inpos<256?1:0; if(!c.full[h]) adma_fill(k,h); return; }   // the driver restarts the transfer at every buffer turnover: a half that is already filled must not be fetched again
  u32 n=bytes/2; s16* p=(s16*)(iop_ram+(c.madr&0x1fffff)); for(u32 i=0;i<n;i++){ if(v&1) wrr(c.tsa,p[i]); else p[i]=rd(c.tsa); c.tsa=(c.tsa+1)&0xfffff; } c.madr+=bytes; u64 g=c.dgen; sif_after((s64)bytes*8+2000,[k,g]{ if(C[k].dgen==g&&C[k].dma) dma_finish(k); }); }
// ---- registers
static void setvol(Vol& v,u16 x){ v.reg=x; if(!(x&0x8000)) v.v=(s16)(x<<1); }
static void w32h(u32& r,u16 v,bool hi){ if(hi) r=(r&0xffff)|((u32)(v&0xf)<<16); else r=(r&0xf0000)|v; }
static void bits(u32& r,u16 v,bool hi){ if(hi) r=(r&0xffff)|((u32)(v&0xff)<<16); else r=(r&0xff0000)|v; }
static void keyon(Core& c,int i){ Voice& v=c.v[i]; v.nax=v.ssa; v.pos=28<<12; v.h1=v.h2=0; memset(v.buf,0,sizeof v.buf); v.env=0; v.phase=0; v.ecnt=0; v.on=true; v.flags=0; v.lsaset=false; c.endx&=~(1u<<i); }
void spu2_w(u32 a,u16 v){ a&=0x7fe; if(a>=0x760&&a<0x7b0){ int k=a>=0x788; Core& c=C[k]; switch(a-0x760-k*0x28){ case 0: setvol(c.ml,v); break; case 2: setvol(c.mr,v); break; case 4: c.evl=v; break; case 6: c.evr=v; break; case 8: c.avl=v; break; case 10: c.avr=v; break; case 12: c.bvl=v; break; case 14: c.bvr=v; break; case 16: case 18: break; default: { int i=(a-0x760-k*0x28-20)/2; if(i<10){ static s16 dummy; (i<8?c.rc[i]:dummy)=(s16)v; if(i>=8) regs[k][0x3f0/2+i-8]=v; } } } return; }
  if(a>=0x7b0){ if(a==0x7c2) irqinfo&=~0; return; } int k=a>=0x400; a&=0x3fe; Core& c=C[k]; regs[k][a/2]=v;
  if(a<0x180){ Voice& q=c.v[a>>4]; switch(a&15){ case 0: setvol(q.l,v); break; case 2: setvol(q.r,v); break; case 4: q.pitch=std::min<u16>(v&0xffff,0x3fff); break; case 6: q.adsr1=v; break; case 8: q.adsr2=v; break; case 10: q.env=v; break; } return; }
  if(a>=0x1c0&&a<0x2e0){ Voice& q=c.v[(a-0x1c0)/12]; u32 o=(a-0x1c0)%12; u32& r=o<4?q.ssa:o<8?q.lsa:q.nax; w32h(r,v,!(o&2)); if(o>=4&&o<8) q.lsaset=true; return; }
  if(a>=0x2e0&&a<0x33c){ bool hi=!(a&2); if(a<0x2e4){ w32h(c.esa,v,hi); c.rpos=0; } else { u32& r=c.ra[(a-0x2e4)/4]; if(hi) r=(r&0xffff)|((u32)v<<16); else r=(r&0xffff0000)|v; } return; }
  switch(a){ case 0x180: case 0x182: bits(c.pmon,v,a&2); break; case 0x184: case 0x186: bits(c.non,v,a&2); break; case 0x188: case 0x18a: bits(c.mixl,v,a&2); break; case 0x18c: case 0x18e: bits(c.mixel,v,a&2); break; case 0x190: case 0x192: bits(c.mixr,v,a&2); break; case 0x194: case 0x196: bits(c.mixer,v,a&2); break;
    case 0x198: c.mmix=v; break; case 0x19a: if(!(v&0x40)) irqinfo&=~(4<<k); c.attr=v&0x7fff; break; case 0x19c: case 0x19e: w32h(c.irqa,v,!(a&2)); break;
    case 0x1a0: case 0x1a2: for(int i=0;i<16;i++) if(v>>i&1){ int q=i+((a&2)?16:0); if(q<24) keyon(c,q); } break; case 0x1a4: case 0x1a6: for(int i=0;i<16;i++) if(v>>i&1){ int q=i+((a&2)?16:0); if(q<24&&c.v[q].phase<3) { c.v[q].phase=3; c.v[q].ecnt=0; } } break;
    case 0x1a8: case 0x1aa: w32h(c.tsa,v,!(a&2)); break; case 0x1ac: wrr(c.tsa,(s16)v); c.tsa=(c.tsa+1)&0xfffff; break; case 0x1b0: c.admas=v; if(!(v&(k+1))) c.adma=false; break; case 0x33c: c.eea=((u32)(v&0xf)<<16)|0xffff; break; case 0x340: case 0x342: c.endx=0; break; } }
u16 spu2_r(u32 a){ a&=0x7fe; if(a>=0x760&&a<0x7b0){ int k=a>=0x788; Core& c=C[k]; switch(a-0x760-k*0x28){ case 0: return c.ml.reg; case 2: return c.mr.reg; case 4: return c.evl; case 6: return c.evr; case 8: return c.avl; case 10: return c.avr; case 12: return c.bvl; case 14: return c.bvr; case 16: return (u16)(c.ml.v>>1); case 18: return (u16)(c.mr.v>>1); } int i=(a-0x760-k*0x28-20)/2; return i<8?c.rc[i]:0; }
  if(a==0x7c2){ return irqinfo; } if(a>=0x7b0) return 0; int k=a>=0x400; a&=0x3fe; Core& c=C[k]; if(a<0x180){ Voice& v=c.v[a>>4]; if((a&15)==10) return (u16)v.env; if((a&15)==12) return (u16)(v.l.v>>1); if((a&15)==14) return (u16)(v.r.v>>1); }
  if(a>=0x1c0&&a<0x2e0){ Voice& q=c.v[(a-0x1c0)/12]; u32 o=(a-0x1c0)%12; u32 r=o<4?q.ssa:o<8?q.lsa:q.nax; return (o&2)?(u16)r:(u16)(r>>16); }
  switch(a){ case 0x19a: return c.attr; case 0x1a8: return (u16)(c.tsa>>16); case 0x1aa: return (u16)c.tsa; case 0x340: return (u16)c.endx; case 0x342: return (u16)(c.endx>>16); case 0x344: return (u16)(((c.attr&0x30)?0x80:0)|(c.dma?0x400:0)); case 0x1b0: return c.admas; } return regs[k][a/2]; }
// ---- voices
static void block(Core& c,int i,Voice& v){ static const int f0[5]={0,60,115,98,122},f1[5]={0,0,-52,-55,-60}; memmove(v.buf,v.buf+28,3*sizeof(s16));
  if(v.flags&1){ c.endx|=1u<<i; v.nax=v.lsa; if(!(v.flags&2)){ v.env=0; v.phase=4; v.on=false; } }
  u16 h=(u16)rd(v.nax); int sh=h&15,fl=std::min(h>>4&15,4); if(sh>12) sh=9; v.flags=(u8)(h>>8); if((v.flags&4)&&!v.lsaset) v.lsa=v.nax&~7u;
  for(int n=0;n<28;n++){ u16 w=(u16)((n&3)?ram[(v.nax+1+(n>>2))&0xfffff]:rd(v.nax+1+(n>>2))); s32 s=(s16)((w>>((n&3)*4)&15)<<12)>>sh; s+=(v.h1*f0[fl]+v.h2*f1[fl]+32)>>6; v.h2=v.h1; v.h1=sat(s); v.buf[3+n]=v.h1; } v.nax=(v.nax+8)&0xfffff; }
static void envstep(Voice& v){ int rate; bool ex,dec; s32 target=-1; switch(v.phase){ case 0: rate=v.adsr1>>8&0x7f; ex=v.adsr1>>15; dec=false; break; case 1: rate=(v.adsr1>>4&15)<<2; ex=true; dec=true; target=((v.adsr1&15)+1)<<11; break; case 2: rate=v.adsr2>>6&0x7f; ex=v.adsr2>>15; dec=v.adsr2>>14&1; break; case 3: rate=(v.adsr2&31)<<2; ex=v.adsr2>>5&1; dec=true; break; default: v.env=0; return; }
  int shift=rate>>2; s32 step=dec?-8+(rate&3):7-(rate&3); int cyc=1<<std::max(0,shift-11); step<<=std::max(0,11-shift); if(ex&&!dec&&v.env>0x6000) cyc*=4; if(rate==0x7f&&v.phase!=3) return; if(++v.ecnt<cyc) return; v.ecnt=0; if(ex&&dec) step=(step*v.env)>>15; v.env+=step;
  if(dec){ if(v.env<0) v.env=0; } if(v.env>0x7fff) v.env=0x7fff; if(v.phase==0&&v.env>=0x7fff) v.phase=1; else if(v.phase==1&&v.env<=target) v.phase=2; else if(v.phase==3&&v.env==0){ v.phase=4; v.on=false; } }
static void volstep(Vol& v){ if(!(v.reg&0x8000)) return; int rate=v.reg&0x7f; bool ex=v.reg>>14&1,dec=v.reg>>13&1; int shift=rate>>2; s32 step=dec?-8+(rate&3):7-(rate&3); int cyc=1<<std::max(0,shift-11); step<<=std::max(0,11-shift); if(ex&&!dec&&v.v>0x6000) cyc*=4; if(++v.cnt<cyc) return; v.cnt=0; if(ex&&dec) step=(step*v.v)>>15; v.v=std::clamp(v.v+step,0,0x7fff); }
// ---- reverb, at 24 kHz per channel with the hardware's 39-tap half-band filter
static const s16 fir[39]={-1,0,2,0,-10,0,35,0,-103,0,266,0,-616,0,1332,0,-2960,0,10246,16384,10246,0,-2960,0,1332,0,-616,0,266,0,-103,0,35,0,-10,0,2,0,-1};
static u32 rad(Core& c,s32 o){ u32 sz=c.eea>=c.esa?c.eea-c.esa+1:1; s64 p=((s64)c.rpos+o)%sz; if(p<0) p+=sz; return c.esa+(u32)p; }
static s32 mul(s32 a,s32 b){ return (a*b)>>15; }
static void reverb(Core& c,s32 il,s32 ir,s32& ol,s32& or_){ c.dp=(c.dp+1)%40; c.dl[c.dp]=il; c.dr[c.dp]=ir; bool L=!(spu2_samples&1); s32* d=L?c.dl:c.dr; s32* u=L?c.ul:c.ur; s32 out=0;
  if(c.attr&0x80||true){ s64 s=0; for(int i=0;i<39;i++) s+=(s64)fir[i]*d[(c.dp+40-i)%40]; s32 in=sat((s32)(s>>15)); enum{FBA,FBB,IIRA0,IIRA1,ACA0,ACA1,ACB0,ACB1,ISA0,ISA1,IIRB0,IIRB1,ACC0,ACC1,ACD0,ACD1,ISB1,ISB0,MA0,MA1,MB0,MB1}; int k=L?0:1; auto& R=c.ra; s16 a=c.rc[0],k1=c.rc[1],k2=c.rc[2],k3=c.rc[3],k4=c.rc[4],w=c.rc[5],ap1=c.rc[6],ap2=c.rc[7]; int ck=(int)(&c-C); s16 inc=(s16)regs[ck][0x3f0/2+k]; auto r=[&](u32 o,s32 x=0){ return (s32)rd(rad(c,(s32)o+x)); }; auto wr=[&](u32 o,s32 v){ if(c.attr&0x80) wrr(rad(c,(s32)o),sat(v)); };
    s32 Lin=mul(inc,in); s32 s0=r(R[IIRA0+k],-1),s1=r(R[IIRB0+k],-1); wr(R[IIRA0+k],s0+mul(sat(Lin+mul(r(R[ISA0+k]),w))-s0,a)); wr(R[IIRB0+k],s1+mul(sat(Lin+mul(r(R[k?ISB1:ISB0]),w))-s1,a));
    s32 o=sat(mul(k1,r(R[ACA0+k]))+mul(k2,r(R[ACB0+k]))+mul(k3,r(R[ACC0+k]))+mul(k4,r(R[ACD0+k]))); s32 fb=r(R[MA0+k]-R[FBA]); o=sat(o-mul(ap1,fb)); wr(R[MA0+k],o); o=sat(mul(o,ap1)+fb); fb=r(R[MB0+k]-R[FBB]); o=sat(o-mul(ap2,fb)); wr(R[MB0+k],o); out=sat(mul(o,ap2)+fb); }
  s32* z=c.ul; z[c.dp]=L?out:0; c.ur[c.dp]=L?0:out; (void)u; s64 a=0,b=0; for(int i=0;i<39;i++){ a+=(s64)fir[i]*c.ul[(c.dp+40-i)%40]; b+=(s64)fir[i]*c.ur[(c.dp+40-i)%40]; } ol=sat((s32)(a>>14)); or_=sat((s32)(b>>14)); if(!L){ u32 sz=c.eea>=c.esa?c.eea-c.esa+1:1; c.rpos=(c.rpos+1)%sz; } }
static void core(int k,s32 xl,s32 xr,s32& ol,s32& or_){ Core& c=C[k]; s32 dl=0,dr=0,wl=0,wr_=0; s32 prev=0; { int sh=c.attr>>10&15,st=c.attr>>8&3; c.ncnt-=4+st; if(c.ncnt<0){ c.ncnt+=0x20000>>sh; if(c.ncnt<0) c.ncnt+=0x20000>>sh; u32 p=((c.noise>>15)^(c.noise>>12)^(c.noise>>11)^(c.noise>>10)^1)&1; c.noise=((c.noise<<1)|p)&0xffff; } }
  for(int i=0;i<24;i++){ Voice& v=c.v[i]; if(!v.on&&v.phase==4){ prev=0; v.out=0; continue; } while(v.pos>=(28u<<12)){ v.pos-=28u<<12; block(c,i,v); } u32 n=v.pos>>12,g=v.pos>>4&255; s32 s; if(c.non>>i&1) s=(s16)c.noise; else { const s16* b=v.buf+n; s=((gauss[255-g]*b[0])>>15)+((gauss[511-g]*b[1])>>15)+((gauss[256+g]*b[2])>>15)+((gauss[g]*b[3])>>15); }
    envstep(v); s=(s*v.env)>>15; v.out=s; u32 p=v.pitch; if((c.pmon>>i&1)&&i) p=std::min<u32>((u32)((s64)p*(prev+0x8000)>>15),0x3fff); prev=s; v.pos+=p; volstep(v.l); volstep(v.r); s32 l=(s*v.l.v)>>15,r=(s*v.r.v)>>15; if(c.mixl>>i&1) dl+=l; if(c.mixr>>i&1) dr+=r; if(c.mixel>>i&1) wl+=l; if(c.mixer>>i&1) wr_+=r; }
  s32 il=0,ir=0; if(c.admas&(k+1)){ u32 b=0x2000+k*0x400; il=(ram[b+c.inpos]*c.bvl)>>15; ir=(ram[b+0x200+c.inpos]*c.bvr)>>15; if(++c.inpos==256){ c.full[0]=false; adma_fill(k,0); } else if(c.inpos==512){ c.inpos=0; c.full[1]=false; adma_fill(k,1); } } else { c.inpos=0; c.full[0]=c.full[1]=false; }
  s32 el=(xl*c.avl)>>15,er=(xr*c.avr)>>15; u16 m=c.mmix; s32 ml=0,mr=0,rl=0,rr=0; if(m&0x800) ml+=sat(dl); if(m&0x400) mr+=sat(dr); if(m&0x200) rl+=sat(wl); if(m&0x100) rr+=sat(wr_); if(m&0x80) ml+=il; if(m&0x40) mr+=ir; if(m&0x20) rl+=il; if(m&0x10) rr+=ir; if(m&8) ml+=el; if(m&4) mr+=er; if(m&2) rl+=el; if(m&1) rr+=er;
  s32 vl,vr; reverb(c,sat(rl),sat(rr),vl,vr); ml+=(vl*c.evl)>>15; mr+=(vr*c.evr)>>15; volstep(c.ml); volstep(c.mr); ol=(sat(ml)*c.ml.v)>>15; or_=(sat(mr)*c.mr.v)>>15; }
void spu2_run(int n,s16* o){ for(int i=0;i<n;i++){ s32 l,r,l2,r2; core(0,0,0,l,r); core(1,l,r,l2,r2); o[i*2]=sat(l2); o[i*2+1]=sat(r2); spu2_samples++; } }
