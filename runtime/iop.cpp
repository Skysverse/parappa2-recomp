// IOP side: loads the original sound modules from the disc, runs their recompiled code on fibers, and provides the IOP kernel natively.
// IOP code runs to idle at each event, so its CPU cost is not modelled; everything it waits for (DMA, timers, disc) is on the event clock.
#include "iop_ops.h"
#include "sif.h"
#include "hw.h"
#include "spu2.h"
#include <windows.h>
#include <deque>
#include <map>
#include <vector>
#include <algorithm>
extern const IOPEntry iop_entries[]; extern const u32 iop_entry_count; extern const IOPModule iop_modules[]; extern const u32 iop_module_count; extern const u32 iop_heap_start;
constexpr s64 IOPC=8*EE_BOOST;                                        // EE cycles per IOP cycle
static std::map<u32,IOPFunc> tab; static IOP irqc; static IOP* cur; static void* host; static bool g_in=false, running=false;
void iop_trap(IOP* c,u32 pc){ fatal("IOP trap at %x (ra %x)",pc,c->r[31]); }
void iop_call(IOP* c,u32 t){ auto it=tab.find(t&0x1fffffff); if(it==tab.end()) fatal("IOP call to unknown address %x (ra %x)",t,c->r[31]); it->second(c,t&0x1fffffff); }
// ---- threads
enum { ID,IR,IW_SLEEP,IW_SEMA,IW_EF,IW_DELAY,IW_RPC };
struct IT{ int st=ID; u32 entry,ssize,stack,arg; int ipri,pri; int wake=0; int obj=0; u32 bits=0,mode=0,res=0; void* fib=nullptr; IOP c; bool used=false; }; static IT* it_[64]; static int curt=-1; static std::vector<void*> dead;
struct IS{ bool used=false; int n,max; std::deque<int> w; }; static IS sem[64]; struct IE{ bool used=false; u32 b; std::deque<int> w; }; static IE ef[64];
static u32 heap; struct Blk{ u32 a,s; }; static std::vector<Blk> blks;
static u32 ialloc(u32 s){ s=(s+0xff)&~0xffu; u32 a=heap; for(size_t i=0;i<=blks.size();i++){ u32 e=i<blks.size()?blks[i].a:0x1c8000; if(e-a>=s){ blks.insert(blks.begin()+i,{a,s}); return a; } a=blks[i].a+blks[i].s; } fatal("IOP memory exhausted (%x)",s); }
static void ifree(u32 a){ for(size_t i=0;i<blks.size();i++) if(blks[i].a==a){ blks.erase(blks.begin()+i); return; } }
static int pick(){ int b=-1; for(int i=1;i<64;i++) if(it_[i]&&it_[i]->used&&it_[i]->st==IR&&(b<0||it_[i]->pri<it_[b]->pri)) b=i; return b; }
static void block(){ SwitchToFiber(host); }                 // give control back; resumed when ready again
static void maybe_yield(){ if(curt<0||g_in) return; int b=pick(); if(b>=0&&it_[b]->pri<it_[curt]->pri) block(); }
static void WINAPI imain(void* p){ IT* t=(IT*)p; IOP* c=&t->c; iop_call(c,t->entry); t->st=ID; dead.push_back(t->fib); t->fib=nullptr; SwitchToFiber(host); }
struct Irq{ int kind; u32 a; }; static std::deque<std::function<void()>> irqs;
struct IH{ u32 fn,arg; }; static std::map<int,IH> handlers;
static u32 call_irq(u32 fn,u32 a0,u32 a1=0,u32 a2=0){ IOP s=irqc; irqc.r[4]=a0; irqc.r[5]=a1; irqc.r[6]=a2; irqc.r[29]=0x1cf000-0x100; irqc.r[31]=0; IOP* pc=cur; cur=&irqc; g_in=true; iop_call(&irqc,fn); g_in=false; cur=pc; u32 r=irqc.r[2]; irqc=s; return r; }
void iop_run(){ if(running) return; running=true; host=GetCurrentFiber(); int guard=0;
  for(;;){ if(++guard>200000) fatal("the IOP never becomes idle"); if(!irqs.empty()){ auto f=std::move(irqs.front()); irqs.pop_front(); f(); continue; } int b=pick(); if(b<0) break; curt=b; IT* t=it_[b]; cur=&t->c; if(!t->fib) t->fib=CreateFiberEx(0x8000,0x40000,FIBER_FLAG_FLOAT_SWITCH,imain,t); SwitchToFiber(t->fib); curt=-1; for(void* f:dead) DeleteFiber(f); dead.clear(); }
  running=false; }
static void kick(){ if(!running) iop_run(); }
static void intr(int n){ irqs.push_back([n]{ auto h=handlers.find(n); if(h!=handlers.end()) call_irq(h->second.fn,h->second.arg); }); kick(); }
void iop_spu_irq(){ intr(9); } void iop_dma_irq(int core){ intr(core?40:36); }
static void wake(int id){ IT* t=it_[id]; t->st=IR; }
static void sleep_us(u64 us){ int id=curt; IT* t=it_[id]; t->st=IW_DELAY; sif_after((s64)us*EE_HZ/1000000,[id,t]{ if(it_[id]==t&&t->st==IW_DELAY){ wake(id); kick(); } }); block(); }
// ---- services
#define A0 c->r[4]
#define A1 c->r[5]
#define A2 c->r[6]
#define A3 c->r[7]
#define SP(o) iop_r32(c->r[29]+(o))
#define RET(v) do{ c->r[2]=(u32)(v); return; }while(0)
static char* P(u32 a){ return (char*)iop_ram+(a&IOP_MASK); }
void iop_native_loadcore(IOP* c,int){ RET(0); }
void iop_native_intrman(IOP* c,int n){ switch(n){ case 4: handlers[A0]={A2,A3}; RET(0); case 5: handlers.erase(A0); RET(0); case 17: if(A0) iop_w32(A0,1); RET(0); case 23: RET(g_in); default: RET(0); } }
void iop_native_stdio(IOP* c,int){ if(g_verbose>=1){ std::string o; const char* f=P(A0); u32 k=1; auto arg=[&]{ u32 v=k<4?c->r[4+k]:SP(k*4); k++; return v; }; while(*f){ if(*f!='%'){ o+=*f++; continue; } std::string s="%"; f++; while(*f&&!isalpha((u8)*f)&&*f!='%') s+=*f++; if(*f=='l') f++; char t=*f?*f++:0; char b[256]; if(t=='%') o+='%'; else if(t=='s'){ s+=t; snprintf(b,256,s.c_str(),P(arg())); o+=b; } else { s+=t; snprintf(b,256,s.c_str(),arg()); o+=b; } } while(!o.empty()&&(o.back()=='\n'||o.back()=='\r')) o.pop_back(); logmsg("[IOP] %s\n",o.c_str()); } RET(0); }
void iop_native_sysclib(IOP* c,int n){ switch(n){ case 12: case 13: memmove(P(A0),P(A1),A2); RET(A0); case 14: memset(P(A0),(int)A1,A2); RET(A0); case 17: memset(P(A0),0,A1); RET(0); case 27: RET(strlen(P(A0))); case 29: RET(strncmp(P(A0),P(A1),A2)); case 36: { char* e; long v=strtol(P(A0),&e,(int)A2); if(A1) iop_w32(A1,(u32)(e-(char*)iop_ram)); RET(v); }
    case 8: { u32 ch=A0&0xff; u32 t=0; if(isupper(ch)) t|=1; if(islower(ch)) t|=2; if(isdigit(ch)) t|=4; if(ch<128&&iscntrl(ch)) t|=32; if(ch==' '||(ch>=9&&ch<=13)) t|=8; if(ch<128&&ispunct(ch)) t|=16; if(ch<128&&isxdigit(ch)&&!isdigit(ch)) t|=64; RET(t); } } fatal("IOP sysclib call %d",n); }
// The same memory, requested by the EE. Unlike a module's request, running out is reported to the caller.
u32 iop_heap_alloc(u32 s){ s=(s+0xff)&~0xffu; u32 a=heap; for(size_t i=0;i<=blks.size();i++){ u32 e=i<blks.size()?blks[i].a:0x1c8000; if(e-a>=s) return ialloc(s); if(i<blks.size()) a=blks[i].a+blks[i].s; } return 0; }
bool iop_heap_free(u32 a){ for(auto& b:blks) if(b.a==a){ ifree(a); return true; } return false; }
void iop_native_sysmem(IOP* c,int n){ if(n==4) RET(ialloc(A1)); ifree(A0); RET(0); }
void iop_native_ioman(IOP* c,int n){ fatal("IOP file call %d ('%s')",n,n==4?P(A0):""); }
void iop_native_thbase(IOP* c,int n){ switch(n){
  case 4: for(int i=1;i<64;i++) if(!it_[i]||!it_[i]->used){ if(!it_[i]) it_[i]=new IT; IT* t=it_[i]; *t=IT{}; t->used=true; t->entry=iop_r32(A0+8); t->ssize=iop_r32(A0+12); t->ipri=t->pri=iop_r32(A0+16); t->stack=ialloc(t->ssize); RET(i); } RET(-400);
  case 5: { if(A0>=64||!it_[A0]) RET(-407); ifree(it_[A0]->stack); it_[A0]->used=false; RET(0); }
  case 6: { if(A0>=64||!it_[A0]||!it_[A0]->used) RET(-407); IT* t=it_[A0]; if(t->st!=ID) RET(-414); memset(&t->c,0,sizeof t->c); t->c.r[4]=A1; t->c.r[29]=t->stack+t->ssize-0x40; t->pri=t->ipri; t->wake=0; t->st=IR; c->r[2]=0; maybe_yield(); return; }
  case 8: { IT* t=it_[curt]; t->used=false; t->st=ID; ifree(t->stack); dead.push_back(t->fib); t->fib=nullptr; block(); return; }
  case 10: { if(A0>=64||!it_[A0]) RET(-407); IT* t=it_[A0]; for(auto& s:sem) s.w.erase(std::remove(s.w.begin(),s.w.end(),(int)A0),s.w.end()); for(auto& e:ef) e.w.erase(std::remove(e.w.begin(),e.w.end(),(int)A0),e.w.end()); t->st=ID; if(t->fib){ dead.push_back(t->fib); t->fib=nullptr; } RET(0); }
  case 14: { int id=A0?(int)A0:curt; it_[id]->pri=A1; c->r[2]=0; maybe_yield(); return; }
  case 20: RET(curt); case 22: { int id=A0?(int)A0:curt; memset(P(A1),0,68); iop_w32(A1+8,it_[id]->st==ID?16:it_[id]->st==IR?1:4); iop_w32(A1+28,it_[id]->ipri); iop_w32(A1+32,it_[id]->pri); RET(0); }
  case 24: { IT* t=it_[curt]; c->r[2]=0; if(t->wake>0){ t->wake--; return; } t->st=IW_SLEEP; block(); return; }
  case 25: case 26: { if(A0>=64||!it_[A0]) RET(-407); IT* t=it_[A0]; c->r[2]=0; if(t->st==IW_SLEEP) wake(A0); else t->wake++; maybe_yield(); return; }
  case 33: c->r[2]=0; sleep_us(A0); return;
  case 34: { u64 v=(u64)(now()/IOPC); iop_w32(A0,(u32)v); iop_w32(A0+4,(u32)(v>>32)); RET(0); }
  case 39: { u64 v=(u64)A0*36864/1000; iop_w32(A1,(u32)v); iop_w32(A1+4,(u32)(v>>32)); RET(0); }
  case 40: { u64 v=((u64)iop_r32(A0+4)<<32|iop_r32(A0))*1000/36864; iop_w32(A1,(u32)(v/1000000)); iop_w32(A2,(u32)(v%1000000)); RET(0); } } fatal("IOP thread call %d",n); }
void iop_native_thsemap(IOP* c,int n){ switch(n){ case 4: for(int i=1;i<64;i++) if(!sem[i].used){ sem[i]={true,(int)iop_r32(A0+8),(int)iop_r32(A0+12),{}}; RET(i); } RET(-400); case 5: { if(A0>=64) RET(-408); sem[A0].used=false; for(int w:sem[A0].w) wake(w); sem[A0].w.clear(); RET(0); }
  case 6: case 7: { if(A0>=64||!sem[A0].used) RET(-408); IS& s=sem[A0]; c->r[2]=0; if(!s.w.empty()){ int w=s.w.front(); s.w.pop_front(); wake(w); } else if(s.n<s.max) s.n++; else c->r[2]=(u32)-420; maybe_yield(); return; }
  case 8: { if(A0>=64||!sem[A0].used) RET(-408); IS& s=sem[A0]; c->r[2]=0; if(s.n>0){ s.n--; return; } it_[curt]->st=IW_SEMA; s.w.push_back(curt); block(); return; } } fatal("IOP semaphore call %d",n); }
static bool efok(u32 b,u32 want,u32 m){ return (m&1)?(b&want)!=0:(b&want)==want; }
void iop_native_thevent(IOP* c,int n){ switch(n){ case 4: for(int i=1;i<64;i++) if(!ef[i].used){ ef[i]={true,iop_r32(A0+8),{}}; RET(i); } RET(-400); case 5: ef[A0&63].used=false; RET(0);
  case 6: case 7: { IE& e=ef[A0&63]; e.b|=A1; for(size_t i=0;i<e.w.size();){ IT* t=it_[e.w[i]]; if(efok(e.b,t->bits,t->mode)){ t->res=e.b; if(t->mode&0x10) e.b=0; wake(e.w[i]); e.w.erase(e.w.begin()+i); } else i++; } c->r[2]=0; maybe_yield(); return; }
  case 8: case 9: ef[A0&63].b&=A1; RET(0);
  case 10: { IE& e=ef[A0&63]; u32 want=A1,m=A2,rp=A3; c->r[2]=0; if(efok(e.b,want,m)){ if(rp) iop_w32(rp,e.b); if(m&0x10) e.b=0; return; } IT* t=it_[curt]; t->bits=want; t->mode=m; t->st=IW_EF; e.w.push_back(curt); block(); if(rp) iop_w32(rp,t->res); return; } } fatal("IOP event flag call %d",n); }
static struct { bool used,on; u32 cmp,fn,arg,presc; u64 gen; } ht[8];
static void ht_arm(int i){ u64 g=ht[i].gen; sif_after((s64)ht[i].cmp*ht[i].presc*IOPC,[i,g]{ if(ht[i].on&&ht[i].gen==g) { irqs.push_back([i]{ u32 r=call_irq(ht[i].fn,ht[i].arg); if(r&&ht[i].on){ ht[i].cmp=r; } else ht[i].on=false; }); ht_arm(i); kick(); } }); }
void iop_native_timrman(IOP* c,int n){ int i=(int)A0-1; switch(n){ case 4: for(int k=0;k<6;k++) if(!ht[k].used){ ht[k]={true,false,0,0,0,A2?A2:1,ht[k].gen+1}; RET(k+1); } RET(-150); case 6: ht[i].used=ht[i].on=false; RET(0); case 20: ht[i].cmp=A1; ht[i].fn=A2; ht[i].arg=A3; RET(0); case 22: ht[i].presc=A3?A3:1; RET(0); case 23: ht[i].on=true; ht[i].gen++; ht_arm(i); RET(0); case 24: { bool o=ht[i].on; ht[i].on=false; ht[i].gen++; RET(o?0:-0x9c); } } fatal("IOP timer call %d",n); }
// ---- SIF
struct Q{ int th; std::deque<std::array<u32,3>> q; u32 sdfn; }; static std::map<u32,Q> qs; struct SD{ u32 fn,buf,q; }; static std::map<u32,SD> sds;
void iop_native_sifman(IOP* c,int n){ switch(n){ case 7: { u32 l=A0; for(u32 i=0;i<A1;i++){ u32 s=iop_r32(l+i*16),d=iop_r32(l+i*16+4)&0x1ffffff,z=iop_r32(l+i*16+8)&0xffffff; memcpy(eep(d),iop_ram+(s&IOP_MASK),z); } RET(1); } case 8: RET(-1); case 29: RET(1); default: RET(0); } }
// The driver reports how far the sound chip has read. The player hears that later by the length of the output queue, so report the
// position that is audible now. The amount is fixed when a stream starts, so the clock never jumps during a song.
int host_audio_delay(); static int heard_lag=0; void song_clock_restart(){ heard_lag=(host_audio_delay()+128)/256; if(heard_lag) logmsg("song clock follows the audible position: %d blocks (%.0f ms) behind the sound chip\n",heard_lag,heard_lag*256/48.0); }
static void song_clock_heard(u32 res){ if(!res||!heard_lag) return; s32 v=(s32)iop_r32(res); if(v>0) iop_w32(res,(u32)std::max(1,v-heard_lag)); }
void iop_native_sifcmd(IOP* c,int n){ switch(n){ case 14: RET(0); case 19: qs[A0]={(int)A1,{},0}; RET(0);
  case 17: { u32 sd=A0,id=A1,fn=A2,buf=A3,q=SP(24); sds[sd]={fn,buf,q}; rpc_iop(id,sd,buf,[sd](u32 f,u32 sz,u32 rec){ auto& s=sds[sd]; auto& qq=qs[s.q]; qq.q.push_back({sd|0u,f|0u,(sz<<0)|0u}); qq.q.back()[2]=sz; static std::map<u32,std::deque<u32>> r; (void)r; qq.sdfn=0; extern std::deque<u32> g_recs[]; g_recs[0].push_back(rec); IT* t=it_[qq.th]; if(t->st==IW_RPC) wake(qq.th); kick(); }); logmsg("[IOP] service %x ready\n",id); RET(0); }
  case 22: { u32 qk=A0; for(;;){ Q& q=qs[qk]; if(q.q.empty()){ it_[curt]->st=IW_RPC; block(); continue; } auto m=q.q.front(); q.q.pop_front(); extern std::deque<u32> g_recs[]; u32 rec=g_recs[0].front(); g_recs[0].pop_front(); SD s=sds[m[0]]; c->r[4]=m[1]; c->r[5]=s.buf; c->r[6]=m[2]; iop_call(c,s.fn); if(m[1]==0x8010) song_clock_heard(c->r[2]); rpc_iop_reply(rec,c->r[2]); } }
  case 23: { u32 rd=A0,src=A1,dst=A2,sz=A3; memcpy(iop_ram+(dst&IOP_MASK),eep(src&0x1ffffff),sz); iop_w32(rd,0); RET(0); }
  case 18: RET(0);                                         // transfers above finish at once
  } fatal("IOP RPC call %d",n); }
std::deque<u32> g_recs[1];
// ---- disc streaming
static u32 st_lsn; static bool st_on;
void iop_native_cdvdman(IOP* c,int n){ switch(n){ case 10: { u32 l,s; if(!disc_find(P(A1),l,s)) RET(0); iop_w32(A0,l); iop_w32(A0+4,s); RET(1); } case 8: RET(0); case 13: RET(2); case 59: st_lsn=A0; st_on=true; { void song_clock_restart(); song_clock_restart(); } VLOG(1,"music stream starts at sector %u\n",A0); RET(1); case 77: case 58: st_lsn=A0; VLOG(1,"music stream seeks to sector %u\n",A0); RET(1); case 60: RET(0x180); case 61: st_on=false; RET(1);
  case 57: { if(!st_on) RET(0); u32 a=A1&IOP_MASK; if(a+(u64)A0*2048>IOP_RAM) fatal("stream read outside IOP memory"); disc_read(st_lsn,A0,iop_ram+a); st_lsn+=A0; if(A3) iop_w32(A3,0); RET(A0); } case 4: case 56: case 75: RET(1); } fatal("IOP disc call %d",n); }
// ---- hardware registers
u32 iop_io_r(u32 a,int sz){ a&=0x1fffffff; if((a&0xfff00000)==0x1f900000){ if(sz==4) return spu2_r(a)|(u32)spu2_r(a+2)<<16; return spu2_r(a); } if(a>=0x1f8010c0&&a<0x1f8010cc) return spu2_dma_r32(0,a-0x1f8010c0)>>((a&3)*8); if(a>=0x1f801500&&a<0x1f80150c) return spu2_dma_r32(1,a-0x1f801500)>>((a&3)*8); VLOG(1,"IOP read %08x\n",a); return 0; }
void iop_io_w(u32 a,u32 v,int sz){ a&=0x1fffffff; if((a&0xfff00000)==0x1f900000){ spu2_w(a,(u16)v); if(sz==4) spu2_w(a+2,(u16)(v>>16)); return; }
  for(int k=0;k<2;k++){ u32 b=k?0x1f801500:0x1f8010c0; if(a>=b&&a<b+12){ u32 r=a-b; if(sz==4) spu2_dma_w32(k,r,v); else { u32 o=spu2_dma_r32(k,r&~3u),sh=(r&3)*8,m=(sz==2?0xffffu:0xffu)<<sh; spu2_dma_w32(k,r&~3u,(o&~m)|((v<<sh)&m)); } return; } } VLOG(1,"IOP write %08x = %x\n",a,v); }
// ---- module loading: read from the disc, relocate to the address the recompiler used, then run the entry point
void iop_reset(){ heap=iop_heap_start; blks.clear(); handlers.clear(); spu2_reset(); }
bool iop_load_module(const std::string& path){ size_t k=path.find_last_of("\\/"); std::string n=path.substr(k+1); n=n.substr(0,n.find('.')); for(u32 i=0;i<iop_module_count;i++) if(n==iop_modules[i].name){ const auto& m=iop_modules[i]; auto d=disc_file("IRX\\"+n+".IRX"); if(d.empty()) fatal("module %s missing on the disc",n.c_str());
    auto w=[&](u32 o){ u32 v; memcpy(&v,&d[o],4); return v; }; auto hw=[&](u32 o){ u16 v; memcpy(&v,&d[o],2); return v; }; u32 pho=w(28),sho=w(32); int pn=hw(44),ps=hw(42),sn=hw(48); u8* b=iop_ram+m.base;
    for(int p=0;p<pn;p++) if(w(pho+p*ps)==1){ u32 o=w(pho+p*ps+4),fs=w(pho+p*ps+16),ms=w(pho+p*ps+20); memcpy(b,&d[o],fs); memset(b+fs,0,ms-fs); }
    auto g=[&](u32 o){ u32 v; memcpy(&v,b+o,4); return v; }; auto p=[&](u32 o,u32 v){ memcpy(b+o,&v,4); }; std::vector<u32> hi;
    for(int s=0;s<sn;s++) if(w(sho+s*40+4)==9){ u32 o=w(sho+s*40+16),z=w(sho+s*40+20); for(u32 j=0;j<z;j+=8){ u32 a=w(o+j),t=w(o+j+4)&255,x=g(a); if(t==2) p(a,x+m.base); else if(t==4) p(a,(x&0xfc000000)|(((x&0x3ffffff)+(m.base>>2))&0x3ffffff)); else if(t==5) hi.push_back(a); else if(t==6){ for(u32 q:hi){ u32 y=g(q); u32 v=((y&0xffff)<<16)+(u32)(s32)(s16)x+m.base; p(q,(y&0xffff0000)|((v+0x8000)>>16&0xffff)); } hi.clear(); p(a,(x&0xffff0000)|((x+m.base)&0xffff)); } } }
    for(int t=1;t<64;t++) if(!it_[t]||!it_[t]->used){ if(!it_[t]) it_[t]=new IT; IT* q=it_[t]; *q=IT{}; q->used=true; q->entry=m.entry; q->ssize=0x1000; q->stack=ialloc(0x1000); q->ipri=q->pri=8; q->c.r[29]=q->stack+0xfc0; q->st=IR; break; } kick(); return true; }
  return true; }                                           // pad, card and SIO2 modules are served natively
void iop_init(){ for(u32 i=0;i<iop_entry_count;i++) tab[iop_entries[i].addr]=iop_entries[i].fn; heap=iop_heap_start; }
