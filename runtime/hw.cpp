// EE hardware: register file, DMA controller (chains, MFIFO, stall control), VIF1, GIF tag parsing, timers.
#include "hw.h"
#include "prof.h"
#include "gfx.h"
#include <vector>
#include <algorithm>
DmaCh dch[10]; u32 d_ctrl,d_pcr,d_sqwc,d_rbor,d_rbsr,d_stadr,d_enable=0x1201;
static const u32 CHB[10]={0x10008000,0x10009000,0x1000a000,0x1000b000,0x1000b400,0x1000c000,0x1000c400,0x1000c800,0x1000d000,0x1000d400};
static int chan_of(u32 a){ for(int i=9;i>=0;i--) if(a>=CHB[i]) return (a-CHB[i])<0x400?i:-1; return -1; }
const u8* dma_ptr(u32 a){ return (a&0x80000000u)?eep(0x70000000+(a&0x3ff0)):eep(a&0x1fffff0); }
void dma_done(int ch,s64 cyc){ ev_in((Ev)(EV_DMA0+ch),std::max<s64>(cyc,16)); }
template<int N> static void on_dma(s64){ dch[N].chcr&=~0x100u; dmac_raise(N); }

// ---- DMA -> VIF1/GIF source chains
static u32 mfifo_ch(){ u32 m=d_ctrl>>2&3; return m==2?1:m==3?2:0; }
static u32 ring(u32 a){ return d_rbor|(a&d_rbsr); }
static s64 g_cost;
static u32 wait_limit(int ch){ u32 std=d_ctrl>>6&3; bool st=(std==1&&ch==1)||(std==2&&ch==2); return st?d_stadr:0xffffffffu; }
// VU1 runs in parallel with the CPU. After each program the VIF1 stream pauses for as long as that program takes, so packets
// the CPU sends through the other GIF paths in the meantime arrive in between, as they do on the console.
static s64 vu_wait; u64 vu_busy_total,vu_runs; void vif1_busy_for(u32 c){ vu_busy_total+=c+16; vu_runs++; vu_wait+=(s64)(c+16)*EE_BOOST; }
static struct { bool ring,end; } xs[10]; static bool g_active[10];
// Sends the rest of the current block (madr/qwc). Returns false if the stream has to pause.
static bool send(int ch,bool mf){ DmaCh& d=dch[ch]; while(d.qwc){ u32 a=mf?ring(d.madr):d.madr,n=d.qwc; if(mf) n=std::min(n,(d_rbor+d_rbsr+16-a)>>4); const u8* p=dma_ptr(a);
    if(ch==1) n=vif1_feed((const u32*)p,n*4)/4; else gif_feed(3,p,n); g_cost+=n*2; d.madr+=n*16; d.qwc-=n; if(vu_wait) return false; } return true; }
static void run_source(int ch){                         // returns when finished or when it has to wait for VU1, ring data or the stall address
  DmaCh& d=dch[ch]; bool mf=mfifo_ch()==(u32)ch; g_cost=0; u32 mode=d.chcr>>2&3; auto finish=[&]{ g_active[ch]=false; xs[ch]={}; dma_done(ch,g_cost*EE_BOOST); }; auto pause=[&]{ s64 w=vu_wait; vu_wait=0; ev_in(EV_VIF1,w+g_cost*EE_BOOST); };
  if(ch==1&&!(d.chcr&1)){ gs_readback((u8*)eep(d.madr&0x1ffffff),d.qwc*16); d.qwc=0; finish(); return; }
  for(int guard=0;;guard++){
    if(guard>2000000) fatal("DMA channel %d chain does not end (tadr %08x)",ch,d.tadr);
    if(!send(ch,mf&&xs[ch].ring)){ pause(); return; }
    if(mode!=1||xs[ch].end){ finish(); return; }
    if(mf&&ring(d.tadr)==ring(dch[8].madr)) return;      // ring empty: continue when SPR_FROM adds data
    u32 ta=mf?ring(d.tadr):d.tadr; const u32* t=(const u32*)dma_ptr(ta); u32 q=t[0]&0xffff,id=t[0]>>28&7,ad=t[1]&~15u; bool irq=t[0]>>31; bool end=false,ringdata=false; u32 src;
    if(id==4&&ad+q*16>wait_limit(ch)) return;            // stall control: wait for STADR to advance
    d.chcr=(d.chcr&0xffff)|(t[0]&0xffff0000u); g_cost+=2;
    switch(id){ case 0: src=ad; d.tadr=ta+16; end=true; break; case 1: src=ta+16; d.tadr=ta+16+q*16; ringdata=true; break; case 2: src=ta+16; d.tadr=ad; ringdata=true; break;
      case 3: case 4: src=ad; d.tadr=ta+16; break;
      case 5: { src=ta+16; ringdata=true; u32 sp=d.chcr>>4&3; u32 nx=ta+16+q*16; if(sp==0) d.asr0=nx; else if(sp==1) d.asr1=nx; else fatal("DMA call stack overflow"); d.chcr=(d.chcr&~0x30u)|((sp+1)<<4); d.tadr=ad; break; }
      case 6: { src=ta+16; ringdata=true; u32 sp=d.chcr>>4&3; if(sp==2) d.tadr=d.asr1; else if(sp==1) d.tadr=d.asr0; else end=true; if(sp) d.chcr=(d.chcr&~0x30u)|((sp-1)<<4); break; }
      default: src=ta+16; ringdata=true; end=true; d.tadr=ta+16+q*16; break; }
    if(mf) d.tadr=(d.tadr>=d_rbor&&d.tadr<=d_rbor+d_rbsr+16)?ring(d.tadr):d.tadr;
    d.madr=src; d.qwc=q; xs[ch].ring=ringdata; xs[ch].end=end||(irq&&(d.chcr&0x80));
    if((d.chcr&0x40)&&ch==1){ vif1_feed(t+2,2); if(vu_wait){ pause(); return; } } } }
static void on_vif1(s64){ if(g_active[1]&&(dch[1].chcr&0x100)) run_source(1); }
static void kick_waiting(){ for(int ch=1;ch<=2;ch++) if(g_active[ch]&&(dch[ch].chcr&0x100)&&!(ch==1&&ev_time[EV_VIF1]!=INT64_MAX)) run_source(ch); }

static void spr_from(){ DmaCh& d=dch[8]; bool mf=(d_ctrl>>2&3)>=2; g_cost=0; u32 mode=d.chcr>>2&3; auto cp=[&](u32 dst,u32 q){ while(q--){ u32 a=mf?ring(dst):dst; memcpy((u8*)dma_ptr(a),eep(0x70000000+(d.sadr&0x3ff0)),16); d.sadr=(d.sadr+16)&0x3ff0; dst+=16; g_cost+=2; } return dst; };
  if(mode==1){ for(;;){ const u32* t=(const u32*)eep(0x70000000+(d.sadr&0x3ff0)); u32 q=t[0]&0xffff,id=t[0]>>28&7,ad=t[1]&~15u; d.sadr=(d.sadr+16)&0x3ff0; d.madr=cp(ad,q); if((d_ctrl>>4&3)==2&&id==0) d_stadr=d.madr; if(id==7) break; } }
  else if(mode==2){ u32 q=d.qwc,s=d_sqwc&255,t=d_sqwc>>16&255; while(q){ u32 n=std::min(q,t?t:q); d.madr=cp(d.madr,n)+s*16; q-=n; } }
  else d.madr=cp(d.madr,d.qwc);
  if(mf) d.madr=ring(d.madr); if((d_ctrl>>4&3)==2) d_stadr=d.madr; d.qwc=0; dma_done(8,g_cost); kick_waiting(); }
static void spr_to(){ DmaCh& d=dch[9]; g_cost=0; auto cp=[&](u32 src,u32 q){ while(q--){ memcpy(eep(0x70000000+(d.sadr&0x3ff0)),dma_ptr(src),16); d.sadr=(d.sadr+16)&0x3ff0; src+=16; g_cost+=2; } return src; };
  u32 mode=d.chcr>>2&3;
  if(mode==1){ if(d.qwc) d.madr=cp(d.madr,d.qwc); for(;;){ const u32* t=(const u32*)dma_ptr(d.tadr); u32 q=t[0]&0xffff,id=t[0]>>28&7,ad=t[1]&~15u; if(d.chcr&0x40){ memcpy(eep(0x70000000+(d.sadr&0x3ff0)),t,16); d.sadr=(d.sadr+16)&0x3ff0; }
      d.chcr=(d.chcr&0xffff)|(t[0]&0xffff0000u); u32 ta=d.tadr; bool end=false; switch(id){ case 0: cp(ad,q); d.tadr=ta+16; end=true; break; case 1: cp(ta+16,q); d.tadr=ta+16+q*16; break; case 2: cp(ta+16,q); d.tadr=ad; break; case 3: case 4: cp(ad,q); d.tadr=ta+16; break; case 7: cp(ta+16,q); end=true; break; default: fatal("SPR_TO tag %d",id); } if(end||((t[0]>>31)&&(d.chcr&0x80))) break; } }
  else if(mode==2){ u32 q=d.qwc,s=d_sqwc&255,t=d_sqwc>>16&255; while(q){ u32 n=std::min(q,t?t:q); d.madr=cp(d.madr,n)+s*16; q-=n; } }
  else d.madr=cp(d.madr,d.qwc); d.qwc=0; dma_done(9,g_cost); }
void dma_start(int ch){ static const u64 gslog=getenv("PR2_GSLOG")?strtoull(getenv("PR2_GSLOG"),nullptr,10):~0ull; if(UNLIKELY(g_field==gslog)) logmsg("[w] == t%lld dma%d start chcr %x madr %x qwc %x tadr %x ctrl %x stadr %x ra %08x sp+ %08x %08x\n",(long long)(now()/EE_BOOST%4920115),ch,dch[ch].chcr,dch[ch].madr,dch[ch].qwc,dch[ch].tadr,d_ctrl,d_stadr,g_cur->r[31].w[0],*(u32*)eep((g_cur->r[29].w[0]+16)&0x1ffffff),*(u32*)eep((g_cur->r[29].w[0]+32)&0x1ffffff)); VLOG(2,"dma%d start chcr %x madr %x qwc %x tadr %x\n",ch,dch[ch].chcr,dch[ch].madr,dch[ch].qwc,dch[ch].tadr);
  if(d_enable&0x10000) return;
  switch(ch){ case 1: case 2: g_active[ch]=true; xs[ch]={}; { u32 id=dch[ch].chcr>>28&7; if((dch[ch].chcr>>2&3)==1&&dch[ch].qwc&&(id==0||id==7)) xs[ch].end=true; } run_source(ch); break; case 3: ipu_out_start(); break; case 4: { DmaCh& d=dch[4]; u32 id=d.chcr>>28&7; d.asr1=(d.chcr>>2&3)==1&&d.qwc&&(id==0||id==7||(d.chcr>>31&&d.chcr&0x80))?0xffffffffu:0; ipu_dma_try(); break; } /* a restarted chain continues from the tag held in CHCR */ case 5: break; case 8: spr_from(); break; case 9: spr_to(); break; default: fatal("DMA channel %d is not implemented",ch); } }

// ---- VIF1
u32 vif1_stat; static struct { u32 cl,wl,mode,mask,row[4],col[4],base,ofst,tops,top,itops,itop,mark,num,code,err; bool dbf,stall,mskp3; u32 cmd,need,addr,cnt,cyc; bool direct; u32 dpos; std::vector<u32> buf; } v1;
bool vif1_stalled(){ return v1.stall; }
void vif1_reset(){ auto b=std::move(v1.buf); v1={}; v1.buf=std::move(b); v1.buf.clear(); vif1_stat=0; }
static void unpack(const u32* data,u32 nw){
  u32 imm=v1.code&0xffff,num=v1.code>>16&255; if(!num) num=256; u32 fmt=v1.code>>24&15,vn=fmt>>2,vl=fmt&3; bool usn=imm&0x4000,m=v1.code>>28&1; u32 ad=(imm&0x3ff)+((imm&0x8000)?v1.tops:0);
  { static s64 want=getenv("PR2_VIFSTAT")?atoll(getenv("PR2_VIFSTAT")):-1; if(UNLIKELY(want>=0&&(s64)g_field==want)){ static int n=0; const u32* q=data; if(n++<70) logmsg("[unpack] V%d-%d num %u addr %03x%s%s cl %u wl %u mode %u mask %d:%08x  %08x %08x %08x %08x %08x %08x\n",vn+1,32>>vl,num,ad,usn?" usn":"",(imm&0x8000)?" top":"",v1.cl,v1.wl,v1.mode,m,v1.mask,q[0],nw>1?q[1]:0,nw>2?q[2]:0,nw>3?q[3]:0,nw>4?q[4]:0,nw>5?q[5]:0); } }
  const u8* p=(const u8*)data; const u8* pe=(const u8*)(data+nw); u32 cl=v1.cl,wl=v1.wl?v1.wl:256; u32 es=vl==0?4:vl==1?2:vl==2?1:2; u32 sz=(vl==3)?2:es*(vn+1); u32 cy=0;
  for(u32 i=0;i<num;i++){ u32 v[4]; bool have=!(cl<wl&&cy>=cl);
    if(have&&p+sz<=pe){ if(vl==3){ u16 q; memcpy(&q,p,2); v[0]=(q&31)<<3; v[1]=(q>>5&31)<<3; v[2]=(q>>10&31)<<3; v[3]=(q>>15)<<7; }
      else { for(u32 k=0;k<=vn;k++){ if(vl==0) memcpy(&v[k],p+k*4,4); else if(vl==1){ u16 q; memcpy(&q,p+k*2,2); v[k]=usn?q:(u32)(s32)(s16)q; } else v[k]=usn?p[k]:(u32)(s32)(s8)p[k]; }
        if(vn==0) v[1]=v[2]=v[3]=v[0]; else if(vn==1){ v[2]=v[0]; v[3]=v[1]; } else if(vn==2) v[3]=(p+sz+es<=pe)?(vl==0?*(const u32*)(p+12):0):0; } p+=sz; } else if(have) memset(v,0,16);
    u32* d=(u32*)(vu1_mem+((ad&0x3ff)<<4)); u32 row=std::min(cy,3u);
    for(int k=0;k<4;k++){ u32 mk=m?(v1.mask>>(row*8+k*2)&3):0; if(!have&&mk==0) mk=1; switch(mk){ case 0: { u32 x=v[k]; if(vl!=3||true){ if(v1.mode==1) x+=v1.row[k]; else if(v1.mode==2){ x+=v1.row[k]; v1.row[k]=x; } } d[k]=x; break; } case 1: d[k]=v1.row[k]; break; case 2: d[k]=v1.col[row]; break; } }
    ad++; cy++; if(cl>=wl){ if(cy>=wl){ ad+=cl-wl; cy=0; } } else if(cy>=wl) cy=0; } }
static void vif_exec(u32 pc,bool cont){ static u32 lastpc; v1.itop=v1.itops; v1.top=v1.tops; vu1_top=v1.top; vu1_itop=v1.itop; if(v1.dbf){ v1.tops=v1.base; v1.dbf=false; } else { v1.tops=v1.base+v1.ofst; v1.dbf=true; } vu1_run(cont?0xffffffffu:pc); (void)lastpc; }
static void vif_finish(){ u32 cmd=v1.cmd; const u32* b=v1.buf.data(); u32 n=(u32)v1.buf.size();
  if(cmd==0x20) v1.mask=b[0]; else if(cmd==0x30) memcpy(v1.row,b,16); else if(cmd==0x31) memcpy(v1.col,b,16);
  else if(cmd==0x4a) vu1_check_program(v1.code&0xffff,b,n); else if(cmd==0x50||cmd==0x51) gif_feed(2,(const u8*)b,n/4); else if(cmd>=0x60) unpack(b,n); v1.buf.clear(); v1.need=0; }
u32 vif1_feed(const u32* w,u32 n){ const u32* w0=w;
  while(n){ if(vu_wait&&!((w-w0)&3)) break;
    if(v1.need){ u32 k=std::min(n,v1.need);
      if(v1.direct){ u32 at=v1.dpos&0xfff,k1=std::min(k,0x1000-at); memcpy(vu1_mem+at*4,w,k1*4); if(k1<k) memcpy(vu1_mem,w+k1,(k-k1)*4); v1.dpos+=k; w+=k; n-=k; v1.need-=k; if(!v1.need) v1.direct=false; continue; }   // plain V4-32 data goes straight to VU memory
      v1.buf.insert(v1.buf.end(),w,w+k); w+=k; n-=k; v1.need-=k; if(!v1.need) vif_finish(); continue; }
    u32 c=*w++; n--; v1.code=c; u32 cmd=v1.cmd=c>>24&0x7f, imm=c&0xffff, num=c>>16&255;
    if((c>>31)){ vif1_stat|=0x800; intc_raise(INTC_VIF1); }
    switch(cmd){ case 0: break; case 1: v1.cl=imm&255; v1.wl=imm>>8; break; case 2: v1.ofst=imm&0x3ff; v1.dbf=false; v1.tops=v1.base; break; case 3: v1.base=imm&0x3ff; break; case 4: v1.itops=imm&0x3ff; break; case 5: v1.mode=imm&3; break;
      case 6: v1.mskp3=imm>>15; break; case 7: v1.mark=imm; vif1_stat|=0x40; break; case 0x10: case 0x11: case 0x13: break; case 0x14: case 0x15: vif_exec(imm,false); break; case 0x17: vif_exec(0,true); break;
      case 0x20: v1.need=1; break; case 0x30: case 0x31: v1.need=4; break; case 0x4a: v1.need=(num?num:256)*2; break; case 0x50: case 0x51: v1.need=(imm?imm:65536)*4; break;
      default: if(cmd>=0x60){ u32 q=num?num:256,vn=cmd>>2&3,vl=cmd&3; u32 cl=v1.cl,wl=v1.wl?v1.wl:256; u32 real=cl>=wl?q:cl*(q/wl)+std::min(q%wl,cl); u32 bits=vl==3?16:(32>>vl)*(vn+1); v1.need=(real*bits+31)/32; if(!v1.need) vif_finish(); else if(vn==3&&vl==0&&cl==wl&&v1.mode==0&&!(cmd&0x10)){ v1.direct=true; v1.dpos=(((c&0x3ff)+((c&0x8000)?v1.tops:0))&0x3ff)*4; } }
        else fatal("unknown VIF1 command %08x",c); } } return (u32)(w-w0); }

// ---- GIF
static struct GifPath { u64 tag0,tag1; u32 left,nreg,reg; bool active; } gp[4]; static u32 gif_mode_q[4]; int gif_path;
void gif_reset(){ memset(gp,0,sizeof gp); }
static void packed(u32 r,const u8* q){ u64 a,b; memcpy(&a,q,8); memcpy(&b,q+8,8);
  switch(r){ case 0: gs_write(0,a); break; case 1: gs_write(1,(a&0xff)|((a>>32&0xff)<<8)|((b&0xff)<<16)|((b>>32&0xff)<<24)|((u64)gif_mode_q[0]<<32)); break;
    case 2: gif_mode_q[0]=(u32)b; gs_write(2,a); break; case 3: gs_write(3,(a&0x3fff)|((a>>32&0x3fff)<<16)); break;
    case 4: { u64 v=(a&0xffff)|((a>>32&0xffff)<<16)|((b>>4&0xffffff)<<32)|((b>>36&0xffull)<<56); gs_write((b>>47&1)?0xc:4,v); break; }
    case 5: { u64 v=(a&0xffff)|((a>>32&0xffff)<<16)|((b&0xffffffffull)<<32); gs_write((b>>47&1)?0xd:5,v); break; }
    case 0xa: gs_write(0xa,(b>>36&0xffull)<<56); break; case 0xe: gs_write((u32)b&0xff,a); break; case 0xf: break; default: gs_write(r,a); } }
void gif_feed(int path,const u8* p,u32 n,bool* eop){ Prof pf(P_GS); gif_path=path; GifPath& g=gp[path];
  while(n){
    if(!g.active){ memcpy(&g.tag0,p,16); p+=16; n--; g.left=(u32)g.tag0&0x7fff; g.nreg=(u32)(g.tag0>>60); if(!g.nreg) g.nreg=16; g.reg=0; u32 flg=(u32)(g.tag0>>58&3); g.active=true; if(g.left&&flg==0) gif_mode_q[0]=0x3f800000;
      if(g.left&&(g.tag0>>46&1)&&flg==0) gs_write(0,g.tag0>>47&0x7ff);
      if(!g.left){ g.active=false; if(g.tag0>>15&1){ if(eop){ *eop=true; return; } } } else if(flg==1) g.left=g.left*g.nreg; continue; }
    u32 flg=(u32)(g.tag0>>58&3);
    if(flg==0&&g.nreg==3&&g.reg==0&&(g.tag1&0xfff)==0x412&&n>=3){ u32 k=std::min(g.left,n/3); gs_strip(p,k); gif_mode_q[0]=((const u32*)p)[(k-1)*12+2]; p+=k*48; n-=k*3; g.left-=k; if(!g.left){ g.active=false; if((g.tag0>>15&1)&&eop){ *eop=true; return; } } continue; }   // texture coordinate, colour, position: the format of all geometry
    if(flg==0){ while(n&&g.left){ packed((u32)(g.tag1>>(g.reg*4)&15),p); p+=16; n--; if(++g.reg==g.nreg){ g.reg=0; g.left--; } } }
    else if(flg==1){ while(n&&g.left){ for(int k=0;k<2&&g.left;k++){ u64 v; memcpy(&v,p+k*8,8); u32 r=(u32)(g.tag1>>(g.reg*4)&15); if(r<0xe) gs_write(r,v); if(++g.reg==g.nreg) g.reg=0; g.left--; } p+=16; n--; } }
    else { u32 k=std::min(n,g.left); gs_image(p,k*16); p+=k*16; n-=k; g.left-=k; }
    if(!g.left){ g.active=false; if((g.tag0>>15&1)&&eop){ *eop=true; return; } } } }
// A VU1 program may send many packets over its run. Each is copied out and delivered at the cycle the program issued it.
extern u32 vu1_input_id,vu1_kick_no,vu1_input_id2;
struct Kick{ s64 t; u32 off,nq,id,id2,obj; }; static std::vector<Kick> kq; static std::vector<u8> kdata; static size_t kpos;
static void on_kick(s64 t){ while(kpos<kq.size()&&kq[kpos].t<=t){ Kick k=kq[kpos++]; if(k.id){ gs_strip_info={k.id,k.id2,k.obj}; } gif_feed(1,kdata.data()+k.off,k.nq); gs_strip_info={}; } if(kpos==kq.size()){ kq.clear(); kdata.clear(); kpos=0; } else ev_at(EV_KICK,kq[kpos].t); }
void vu1_run_object(u32 h){ for(size_t i=kq.size();i>kpos&&vu1_kick_no;i--,vu1_kick_no--) kq[i-1].obj=h; }     // the packets of the run that just ended
void vu1_xgkick(u32 a,u32 cyc){ a&=0x3ff; u32 off=(u32)kdata.size(),n=0; auto take=[&](u32 q){ while(q){ u32 k=std::min(q,1024-a); kdata.insert(kdata.end(),vu1_mem+a*16,vu1_mem+(a+k)*16); a=(a+k)&0x3ff; q-=k; n+=k; } };
  for(;;){ u64 t0; memcpy(&t0,vu1_mem+a*16,8); u32 nl=(u32)t0&0x7fff,nr=(u32)(t0>>60),fl=(u32)(t0>>58&3); if(!nr) nr=16; take(1+(fl==0?nl*nr:fl==1?(nl*nr+1)/2:nl)); if(t0>>15&1) break; if(n>4096) fatal("XGKICK packet without an end"); }
  static const u64 vl=getenv("PR2_VULOG")?strtoull(getenv("PR2_VULOG"),nullptr,10):~0ull; if(UNLIKELY(g_field==vl)){ u64 t0,t1; memcpy(&t0,kdata.data()+off,8); memcpy(&t1,kdata.data()+off+8,8); logmsg("[kick] %u qw tag %llx regs %llx\n",n,t0,t1); }
  Kick k{now()+vu_wait+(s64)cyc*EE_BOOST,off,n,0,0,0}; if(gs_gpu_on()){ k.id=(vu1_input_id+vu1_kick_no*0x9e3779b1u)|1; k.id2=(vu1_input_id2+vu1_kick_no*0x85ebca77u)|1; } kq.push_back(k); vu1_kick_no++; if(kq.size()-kpos==1) ev_at(EV_KICK,kq.back().t); }

// ---- timers
static struct { u32 mode,comp,hold; s64 base; } tm[4];
static s64 tdiv(int i){ switch(tm[i].mode&3){ case 0: return 2*EE_BOOST; case 1: return 32*EE_BOOST; case 2: return 512*EE_BOOST; default: return VBL_NUM/VBL_DEN/LINES; } }
static u32 tcount(int i){ if(!(tm[i].mode&0x80)) return (u32)tm[i].base&0xffff; return (u32)((now()-tm[i].base)/tdiv(i))&0xffff; }
static void tset(int i,u32 v){ tm[i].base=(tm[i].mode&0x80)?now()-(s64)(v&0xffff)*tdiv(i):(v&0xffff); }

// ---- register file
static u32 gif_ctrl_r; static u32 spin_a; static int spin_n;
static void spin(EE* c,u32 a){ if(a==spin_a){ if(++spin_n>8) c->cyc-=2000; } else { spin_a=a; spin_n=0; } }   // polled hardware: let time pass quickly
u32 io_r32(EE* c,u32 a){
  if((a&0xffff0000u)==0x12000000) return (u32)(gs_priv_r(a&~7u)>>((a&4)*8));
  if(a<0x10002000){ int i=a>>11&3; switch(a&0x7f0){ case 0: spin(c,a); return tcount(i); case 0x10: return tm[i].mode; case 0x20: return tm[i].comp; default: return tm[i].hold; } }
  if((a&0xfffff000u)==0x10002000) return ipu_r32(a);
  int ch=a>=0x10008000&&a<0x1000e000?chan_of(a):-1; if(ch>=0){ DmaCh& d=dch[ch]; switch(a-CHB[ch]){ case 0: if(d.chcr&0x100) spin(c,a); return d.chcr; case 0x10: return d.madr; case 0x20: return d.qwc; case 0x30: return d.tadr; case 0x40: return d.asr0; case 0x50: return d.asr1; case 0x80: return d.sadr; } return 0; }
  switch(a){ case 0x10003000: return gif_ctrl_r; case 0x10003020: return 0; case 0x10003800: return 0; case 0x10003c00: return vif1_stat|(ev_time[EV_VIF1]!=INT64_MAX?4u:0u); case 0x10003c30: return v1.err; case 0x10003c50: return v1.mark; case 0x1000e000: return d_ctrl; case 0x1000e010: return dmac_stat_read(); case 0x1000e020: return d_pcr; case 0x1000e030: return d_sqwc; case 0x1000e040: return d_rbsr; case 0x1000e050: return d_rbor; case 0x1000e060: return d_stadr;
    case 0x1000f000: spin(c,a); return intc_stat; case 0x1000f010: return intc_mask; case 0x1000f130: return 0; case 0x1000f430: case 0x1000f440: return 0; case 0x1000f520: return d_enable; }
  VLOG(1,"read of hardware register %08x\n",a); return 0; }
void io_w32(EE* c,u32 a,u32 v){
  if((a&0xffff0000u)==0x12000000){ gs_priv_w(a,v); return; }
  if(a<0x10002000){ int i=a>>11&3; switch(a&0x7f0){ case 0: tset(i,v); break; case 0x10: { u32 n=tcount(i); tm[i].mode=v&0x3ff; tset(i,(v&0x40)?0:n); break; } case 0x20: tm[i].comp=v; break; case 0x30: tm[i].hold=v; } return; }
  if((a&0xfffff000u)==0x10002000){ ipu_w32(a,v); return; }
  int ch=a>=0x10008000&&a<0x1000e000?chan_of(a):-1; if(ch>=0){ DmaCh& d=dch[ch]; switch(a-CHB[ch]){ case 0: { bool was=d.chcr&0x100; d.chcr=v; if((v&0x100)&&!was) dma_start(ch); else if(!(v&0x100)&&was){ g_active[ch]=false; ev_off((Ev)(EV_DMA0+ch)); if(ch==1) ev_off(EV_VIF1); } break; } case 0x10: d.madr=v; break; case 0x20: d.qwc=v&0xffff; break; case 0x30: d.tadr=v; break; case 0x40: d.asr0=v; break; case 0x50: d.asr1=v; break; case 0x80: d.sadr=v&0x3fff; break; } return; }
  switch(a){ case 0x10003000: gif_ctrl_r=v; if(v&1) gif_reset(); return; case 0x10003c00: if(v&0x800000) return; return; case 0x10003c10: if(v&1) vif1_reset(); if(v&8){ vif1_stat&=~0x3f00u; v1.stall=false; } return; case 0x10003c20: case 0x10003c30: v1.err=v; return; case 0x10003810: case 0x10003830: return;
    case 0x1000e000: d_ctrl=v; kick_waiting(); return; case 0x1000e010: dmac_stat_write(v); return; case 0x1000e020: d_pcr=v; return; case 0x1000e030: d_sqwc=v; return; case 0x1000e040: d_rbsr=v; return; case 0x1000e050: d_rbor=v; return; case 0x1000e060: d_stadr=v; kick_waiting(); return;
    case 0x1000f000: intc_stat&=~v; return; case 0x1000f010: intc_mask^=v; return; case 0x1000f180: { static std::string l; if(v=='\n'){ logmsg("[EE] %s\n",l.c_str()); l.clear(); } else l+=(char)v; return; } case 0x1000f590: d_enable=v; if(!(v&0x10000)) for(int i=0;i<10;i++) if((dch[i].chcr&0x100)&&ev_time[EV_DMA0+i]==INT64_MAX&&i!=5) dma_start(i); return; case 0x1000f430: case 0x1000f440: case 0x1000f500: case 0x1000f510: case 0x1000f100: case 0x1000f120: case 0x1000f140: case 0x1000f150: return; }
  VLOG(1,"write of hardware register %08x = %08x\n",a,v); }
u8 io_r8(EE* c,u32 a){ return (u8)(io_r32(c,a&~3u)>>((a&3)*8)); } u16 io_r16(EE* c,u32 a){ return (u16)(io_r32(c,a&~3u)>>((a&2)*8)); }
u64 io_r64(EE* c,u32 a){ if((a&0xffff0000u)==0x12000000) return gs_priv_r(a); if((a&0xfffff000u)==0x10002000) return ipu_r64(a); return io_r32(c,a); }
__m128i io_r128(EE* c,u32 a){ if(a==0x10005000){ alignas(16) u8 b[16]; gs_readback(b,16); return _mm_load_si128((__m128i*)b); } return _mm_set_epi64x(0,(s64)io_r64(c,a)); }
void io_w8(EE* c,u32 a,u32 v){ if(a==0x1000f180||(a&3)==0){ io_w32(c,a&~3u,v&255); return; } if((a&3)==2){ int ch=chan_of(a&~3u); if(ch>=0){ fatal("8-bit write to DMA register %08x",a); } } fatal("8-bit write to %08x",a); }
void io_w16(EE* c,u32 a,u32 v){ if(!(a&2)) io_w32(c,a,v&0xffff); else fatal("16-bit write to %08x",a); }
void io_w64(EE* c,u32 a,u64 v){ if((a&0xffff0000u)==0x12000000) gs_priv_w(a,v); else io_w32(c,a,(u32)v); }
void io_w128(EE* c,u32 a,__m128i v){ alignas(16) u32 w[4]; _mm_store_si128((__m128i*)w,v); switch(a&~0xfu){ case 0x10004000: return; case 0x10005000: vif1_feed(w,4); return; case 0x10006000: gif_feed(3,(u8*)w,1); return; case 0x10007010: ipu_infifo((u8*)w,1); return; } io_w32(c,a,w[0]); }
void hw_init(){ ev_fn[EV_VIF1]=on_vif1; ev_fn[EV_KICK]=on_kick; ev_fn[EV_DMA0+1]=on_dma<1>; ev_fn[EV_DMA0+2]=on_dma<2>; ev_fn[EV_DMA0+3]=on_dma<3>; ev_fn[EV_DMA0+4]=on_dma<4>; ev_fn[EV_DMA0+8]=on_dma<8>; ev_fn[EV_DMA0+9]=on_dma<9>; v1.buf.reserve(1<<16); }
// CPCOND0 is true once every DMA channel selected in PCR has completed.
bool ee_cpcond0(EE* c){ bool r=((dmac_stat|~d_pcr)&0x3ff)==0x3ff; if(!r) c->cyc=-1; return r; }   // polled in a loop: go straight to the next event
