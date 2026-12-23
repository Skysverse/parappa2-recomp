// Memory map, function dispatch, event clock and the PS2 EE kernel services, implemented natively.
#include "ee_core.h"
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <deque>
#include <vector>
#include <algorithm>
extern const EEEntry ee_entries[]; extern const u32 ee_entry_count;
int g_verbose=0;
static FILE* g_log;
void logmsg(const char* f,...){ if(!g_log) g_log=fopen("parappa2.log","w"); va_list a; va_start(a,f); char b[2048]; vsnprintf(b,sizeof b,f,a); va_end(a);
  fputs(b,stdout); if(g_log){ fputs(b,g_log); fflush(g_log); } }
void fatal(const char* f,...){ va_list a; va_start(a,f); char b[2048]; vsnprintf(b,sizeof b,f,a); va_end(a); logmsg("FATAL: %s\n",b); logmsg("%s",dump_threads().c_str());
  if(!GetEnvironmentVariableA("PR2_HEADLESS",nullptr,0)) MessageBoxA(nullptr,b,"PaRappa the Rapper 2",MB_ICONERROR); fflush(stdout); TerminateProcess(GetCurrentProcess(),3); __builtin_unreachable(); }

// ---- memory
void mem_init(){
  if(!VirtualAlloc((void*)EE_BASE,0x100000000ull,MEM_RESERVE,PAGE_NOACCESS)) fatal("cannot reserve the guest address window (%lu)",GetLastError());
  VirtualFree((void*)EE_BASE,0,MEM_RELEASE);
  HANDLE m=CreateFileMappingA(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,0x2000000,nullptr);
  for(u32 a:{0u,0x20000000u,0x30000000u,0x80000000u,0xA0000000u}) if(!MapViewOfFileEx(m,FILE_MAP_ALL_ACCESS,0,0,0x2000000,(void*)(EE_BASE+a))) fatal("cannot map guest RAM at %x (%lu)",a,GetLastError());
  if(!VirtualAlloc((void*)(EE_BASE+0x70000000),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)) fatal("cannot map the scratchpad");
}

// ---- dispatch
constexpr u32 TB=0x100000, TE=0x185394;
static EEFunc g_tab[(TE-TB)/4+1];
void ee_table_init(){ for(u32 i=0;i<ee_entry_count;i++) g_tab[(ee_entries[i].addr-TB)>>2]=ee_entries[i].fn; }
EEFunc ee_lookup(EE* c,u32 t,u32 from){ if(t>=TB&&t<TE&&!(t&3)){ EEFunc f=g_tab[(t-TB)>>2]; if(LIKELY(f!=nullptr)) return f; } fatal("call to unknown address %08x from %08x (ra %08x)",t,from,U32(31)); }
void ee_trap(EE* c,u32 pc,const char* w){ fatal("trap '%s' at %08x (ra %08x v0 %08x a0 %08x)",w,pc,U32(31),U32(2),U32(4)); }

// ---- event clock
s64 ev_time[EV_COUNT]; EvFn ev_fn[EV_COUNT];
EE* g_cur; static s64 g_next; u64 g_field;
s64 now(){ return g_next-(g_cur?g_cur->cyc:0); }
static void rearm(){ s64 t=now(); s64 n=INT64_MAX; for(s64 e:ev_time) n=std::min(n,e); if(n>t+0x20000000) n=t+0x20000000; g_next=n; g_cur->cyc=(s32)(n-t); }
void ev_at(Ev e,s64 t){ ev_time[e]=t; if(g_cur&&t<g_next) rearm(); }
void ev_in(Ev e,s64 dt){ ev_at(e,now()+dt); }
void ev_off(Ev e){ ev_time[e]=INT64_MAX; }

// ---- interrupts
u32 intc_stat,intc_mask,dmac_stat;
struct Handler { int id; u32 fn,arg,gp; };
static std::vector<Handler> h_intc[16],h_dmac[16];
static int g_hid=1; static bool g_ie=true, g_inirq=false, g_resched=false;
static u32 g_enintc,g_endmac;
static EE g_irq;
static bool irq_pending(){ return (intc_stat&g_enintc)||(dmac_stat&g_endmac&0x3ff); }
void intc_raise(int n){ intc_stat|=1u<<n; if(g_cur&&(g_enintc>>n&1)){ s64 t=now(); g_next=t-1; g_cur->cyc=-1; } }
void dmac_raise(int n){ dmac_stat|=1u<<n; if(g_cur&&(g_endmac>>n&1)){ s64 t=now(); g_next=t-1; g_cur->cyc=-1; } }
u32 dmac_stat_read(){ return dmac_stat; }
void dmac_stat_write(u32 v){ dmac_stat&=~(v&0xffff); dmac_stat^=v&0xffff0000; }
static void setcur(EE* n){ if(g_cur&&n!=g_cur){ n->cyc=g_cur->cyc; memcpy(n->vf,g_cur->vf,sizeof n->vf); n->vacc=g_cur->vacc; n->vq=g_cur->vq; n->vI=g_cur->vI; n->vr=g_cur->vr;
    memcpy(n->vi,g_cur->vi,sizeof n->vi); n->vstatus=g_cur->vstatus; n->vmac=g_cur->vmac; n->vclip=g_cur->vclip; } g_cur=n; }
u32 ee_call(u32 fn,u32 a0,u32 a1,u32 a2,u32 a3){           // nested use is safe: the caller's interrupt context is saved
  EE* prev=g_cur; EE save; bool nested=prev==&g_irq; if(nested) save=g_irq; bool pi=g_inirq; g_inirq=true;
  EE* c=&g_irq; if(!nested){ memset(&g_irq.r,0,sizeof g_irq.r); U64(29)=0x7f000; } else U64(29)=(U64(29)-0x400)&~0xfull;
  U64(28)=0x38e070; setcur(c); U64(4)=(s64)(s32)a0; U64(5)=(s64)(s32)a1; U64(6)=(s64)(s32)a2; U64(7)=(s64)(s32)a3; U64(31)=0;
  ee_lookup(c,fn,0)(c,fn); u32 r=U32(2); s32 cy=c->cyc;
  if(nested){ g_irq=save; g_irq.cyc=cy; } else setcur(prev); g_inirq=pi; return r; }
static void deliver(){
  bool any=true;
  while(any){ any=false;
    for(int i=0;i<16;i++) if((intc_stat&g_enintc)>>i&1){ any=true; intc_stat&=~(1u<<i); auto hs=h_intc[i]; for(auto& h:hs) if((s32)ee_call(h.fn,i,h.arg)==-1) break; }
    for(int i=0;i<10;i++) if((dmac_stat&g_endmac)>>i&1){ any=true; dmac_stat&=~(1u<<i); auto hs=h_dmac[i]; for(auto& h:hs) if((s32)ee_call(h.fn,i,h.arg)==-1) break; }
  } }

// ---- threads
enum TState { T_FREE,T_DORMANT,T_READY,T_RUN,T_SLEEP,T_SEMA };
struct Thread { TState st=T_FREE; int id; u32 entry,stack,size,gp; int ipri,pri; int wake=0; int sema=-1; bool susp=false; bool del=false; u32 arg=0; void* fiber=nullptr; EE ctx; };
struct Sema { bool used=false; int count,max; u32 attr,opt; std::deque<int> wait; };
static Thread* th[256]; static Sema se[256]; static std::deque<int> rq[128]; static int g_tid=-1; static void* g_idle; static std::vector<void*> g_dead;
static struct Alarm{ s64 t; int id; u32 fn,arg,ticks; }; static std::vector<Alarm> g_alarms; static int g_alid=1;
static const char* stn[]={"free","dormant","ready","run","sleep","sema"};
std::string dump_threads(){ std::string s; char b[256]; for(auto t:th) if(t&&t->st!=T_FREE){ snprintf(b,sizeof b,"  thread %d entry %08x pri %d %s sema %d ra %08x%s\n",t->id,t->entry,t->pri,stn[t->st],t->sema,(&t->ctx)->r[31].w[0],t->id==g_tid?" <current>":""); s+=b; } return s; }
static void ready(Thread* t,bool front=false){ t->st=T_READY; if(t->susp) return; if(front) rq[t->pri].push_front(t->id); else rq[t->pri].push_back(t->id); if(g_tid<0||t->pri<th[g_tid]->pri||th[g_tid]->st!=T_RUN) g_resched=true; }
static void unready(Thread* t){ auto& q=rq[t->pri]; q.erase(std::remove(q.begin(),q.end(),t->id),q.end()); }
static int best(){ for(int p=0;p<128;p++) if(!rq[p].empty()) return rq[p].front(); return -1; }
static void run_events(){ for(;;){ s64 t=now(); int e=-1; s64 bt=t+1; for(int i=0;i<EV_COUNT;i++) if(ev_time[i]<bt){ bt=ev_time[i]; e=i; } if(e<0) break; ev_time[e]=INT64_MAX; ev_fn[e](bt); } }
static EE g_idlectx;
static void reap(){ for(void* f:g_dead) DeleteFiber(f); g_dead.clear(); }
// Pick the next thread. With nothing ready, advance the clock straight to the next event.
static void schedule(){
  g_resched=false;
  for(;;){ int n=best();
    if(n>=0){ Thread* t=th[n]; rq[t->pri].pop_front(); t->st=T_RUN; if(n==g_tid){ setcur(&t->ctx); return; } g_tid=n; setcur(&t->ctx); SwitchToFiber(t->fiber); reap(); return; }
    if(g_cur!=&g_idlectx) setcur(&g_idlectx);
    s64 nx=INT64_MAX; for(s64 e:ev_time) nx=std::min(nx,e); if(nx==INT64_MAX) fatal("deadlock: no runnable thread and no pending event");
    if(nx>now()){ g_next=nx; g_cur->cyc=0; }
    run_events(); if(g_ie||true) if(irq_pending()) deliver(); } }
static void preempt(){ if(g_inirq||!g_resched) return; int n=best(); if(n<0){ g_resched=false; return; } Thread* t=g_tid>=0?th[g_tid]:nullptr;
  if(t&&t->st==T_RUN){ if(th[n]->pri>=t->pri){ g_resched=false; return; } t->st=T_READY; rq[t->pri].push_front(t->id); } schedule(); }
void ee_watch(const char*); void ee_event(EE* c){ ee_watch("event"); run_events(); if(g_ie&&!g_inirq&&irq_pending()) deliver(); rearm(); if(g_ie) preempt(); rearm(); }
static void WINAPI thread_main(void* p){ reap(); Thread* t=(Thread*)p; _mm_setcsr(0xffc0); EE* c=&t->ctx; ee_lookup(c,t->entry,0)(c,t->entry);
  t->st=T_DORMANT; g_dead.push_back(t->fiber); t->fiber=nullptr; if(t->del){ t->st=T_FREE; } g_tid=-1; schedule(); fatal("dead thread resumed"); }
static void start(Thread* t,u32 arg){ t->arg=arg; t->pri=t->ipri; t->wake=0; EE* c=&t->ctx; s32 cy=c->cyc; memset(c,0,sizeof *c); c->cyc=cy; c->fcr31=0x01000001; c->vf[0].f[3]=1.0f; U64(4)=(s64)(s32)arg; U64(28)=(s64)(s32)t->gp; U64(29)=(s64)(s32)((t->stack+t->size-0x20)&~15u);   // the kernel pops its 0x2a0-byte save frame before the thread runs
  t->fiber=CreateFiberEx(0x10000,0x100000,FIBER_FLAG_FLOAT_SWITCH,thread_main,t); if(!t->fiber) fatal("CreateFiber failed"); ready(t); }
static void unwait(Thread* t){ if(t->st==T_SEMA){ auto& q=se[t->sema].wait; q.erase(std::remove(q.begin(),q.end(),t->id),q.end()); t->sema=-1; } if(t->st==T_READY) unready(t); }
static void end_self(bool del){ Thread* t=th[g_tid]; g_dead.push_back(t->fiber); t->fiber=nullptr; t->st=del?T_FREE:T_DORMANT; g_tid=-1; schedule(); fatal("ended thread resumed"); }
static void alarm_arm(){ s64 n=INT64_MAX; for(auto& a:g_alarms) n=std::min(n,a.t); ev_time[EV_ALARM]=INT64_MAX; if(n!=INT64_MAX) ev_at(EV_ALARM,n); }
static void on_alarm(s64 t){ for(size_t i=0;i<g_alarms.size();){ if(g_alarms[i].t<=t){ Alarm a=g_alarms[i]; g_alarms.erase(g_alarms.begin()+i); ee_call(a.fn,a.id,a.ticks,a.arg); i=0; } else i++; } alarm_arm(); }

// ---- vertical blank
static u32 g_vsf[2]; u32 gs_csr_field; u32 gs_csr_vs;
static s64 vbl_time(u64 n){ return (s64)((__int128)n*VBL_NUM/VBL_DEN); }
static void on_vbl_start(s64 t){ g_field++; gs_csr_field^=1; gs_csr_vs=1; if(g_vsf[0]){ *(u32*)eep(g_vsf[0])=1; *(u64*)eep(g_vsf[1])=(u64)(gs_csr_field<<13)|8; g_vsf[0]=0; }
  intc_raise(INTC_VBON); host_vsync(); ev_time[EV_VBL_END]=t+VBL_NUM/VBL_DEN*22/LINES; ev_time[EV_VBL_START]=vbl_time(g_field+1); }
static void on_vbl_end(s64){ intc_raise(INTC_VBOFF); }

u32 ee_mfc0(EE* c,u32 r){ if(r==12) return 0x70020c01|(g_ie?0x10000:0); if(r==9) return (u32)now(); return c->cop0[r]; }
void ee_mtc0(EE* c,u32 r,u32 v){ c->cop0[r]=v; }
void ee_ei(EE* c){ g_ie=true; if(irq_pending()||g_resched){ s64 t=now(); g_next=t-1; c->cyc=-1; } }
void ee_di(EE*){ g_ie=false; }
u32 vu0_cfc(EE* c,u32 r){ if(r<16) return c->vi[r]; switch(r){ case 16: return c->vstatus; case 17: return c->vmac; case 18: return c->vclip; case 20: return c->vr&0x7fffff; case 21: return vu_b(c->vI); case 22: return vu_b(c->vq); case 28: return c->vfbrst; case 29: return 0; } return 0; }
void vu0_ctc(EE* c,u32 r,u32 v){ if(r==0) return; if(r<16){ c->vi[r]=(u16)v; return; } switch(r){ case 16: c->vstatus=(c->vstatus&0x3f)|(v&0xfc0); break; case 18: c->vclip=v&0xffffff; break; case 20: c->vr=0x3f800000|(v&0x7fffff); break; case 21: c->vI=vu_f(v); break; case 22: c->vq=vu_f(v); break; case 28: c->vfbrst=v&0xc0c; break; } }

static u32 g_heap_end; static u32 g_osd=0; static u64 g_imr=0xff00; void gs_setcrt(int i,int m,int f);
void ee_watch(const char*);
void ee_syscall(EE* c,u32 pc){ ee_watch("syscall");
  s32 n=S32(3); bool in=n<0; if(in) n=-n; u32 a0=U32(4),a1=U32(5),a2=U32(6),a3=U32(7),t0=U32(8); s64 r=0; auto RET=[&](s64 v){ U64(2)=(u64)v; };
  VLOG(3,"syscall %d%s (%x,%x,%x,%x) ra %08x t%d\n",n,in?"i":"",a0,a1,a2,a3,U32(31),g_tid);
  switch(n){
  case 2: gs_setcrt(a0,a1,a2); return;
  case 4: case 36: case 35: if(n==4){ logmsg("guest called Exit(%d)\n",a0); quit((int)a0); } end_self(n==36); return;
  case 6: case 7: logmsg("guest asked to load '%s'\n",(char*)eep(a0)); quit(0);
  case 13: case 14: case 15: return RET(0);
  case 16: case 18: { auto& v=(n==16?h_intc:h_dmac)[a0&15]; Handler h{g_hid++,a1,a3,0}; if((s32)a2==0) v.insert(v.begin(),h); else v.push_back(h); return RET(h.id); }
  case 17: case 19: { auto& v=(n==17?h_intc:h_dmac)[a0&15]; for(size_t i=0;i<v.size();i++) if(v[i].id==(int)a1) v.erase(v.begin()+i); return RET((s64)v.size()); }
  case 20: case 26: r=!(g_enintc>>a0&1); g_enintc|=1u<<a0; if(g_ie&&!g_inirq&&irq_pending()){ g_next=now()-1; c->cyc=-1; } return RET(r);
  case 21: case 27: r=g_enintc>>a0&1; g_enintc&=~(1u<<a0); return RET(r);
  case 22: case 28: r=!(g_endmac>>a0&1); g_endmac|=1u<<a0; if(g_ie&&!g_inirq&&irq_pending()){ g_next=now()-1; c->cyc=-1; } return RET(r);
  case 23: case 29: r=g_endmac>>a0&1; g_endmac&=~(1u<<a0); return RET(r);
  case 252: case 254: { Alarm a{now()+(s64)(a0&0xffff)*(VBL_NUM/VBL_DEN/LINES),g_alid++,a1,a2,a0}; g_alarms.push_back(a); alarm_arm(); return RET(a.id); }
  case 253: case 255: for(size_t i=0;i<g_alarms.size();i++) if(g_alarms[i].id==(int)a0){ g_alarms.erase(g_alarms.begin()+i); alarm_arm(); return RET(0); } return RET(-1);
  case 32: { u32* p=(u32*)eep(a0); for(int i=1;i<256;i++) if(!th[i]||th[i]->st==T_FREE){ if(!th[i]) th[i]=(Thread*)_aligned_malloc(sizeof(Thread),16),new(th[i]) Thread; Thread* t=th[i]; *t=Thread{}; t->id=i; t->st=T_DORMANT; t->entry=p[1]; t->stack=p[2]; t->size=p[3]; t->gp=p[4]; t->ipri=t->pri=p[5]; return RET(i); } return RET(-1); }
  case 33: if(a0<256&&th[a0]&&th[a0]->st==T_DORMANT){ th[a0]->st=T_FREE; return RET(a0); } return RET(-1);
  case 34: if(a0>=256||!th[a0]||th[a0]->st!=T_DORMANT) return RET(-1); start(th[a0],a1); RET(a0); break;
  case 37: { if(a0>=256||!th[a0]||(int)a0==g_tid||th[a0]->st<=T_DORMANT) return RET(-1); Thread* t=th[a0]; unwait(t); g_dead.push_back(t->fiber); t->fiber=nullptr; t->st=T_DORMANT; return RET(a0); }
  case 41: case 42: { if(a0>=256||!th[a0]||th[a0]->st==T_FREE) return RET(-1); Thread* t=th[a0]; r=t->pri; if(t->st==T_READY){ unready(t); t->pri=a1; ready(t); } else { t->pri=a1; if(t->st==T_RUN){ int b=best(); if(b>=0&&th[b]->pri<t->pri) g_resched=true; } } RET(r); break; }
  case 43: case 44: { auto& q=rq[a0&127]; Thread* t=g_tid>=0?th[g_tid]:nullptr; if(t&&!g_inirq&&t->pri==(int)a0&&!q.empty()){ RET(a0); t->st=T_READY; q.push_back(t->id); schedule(); rearm(); return; } if(q.size()>1){ q.push_back(q.front()); q.pop_front(); } return RET(a0); }
  case 45: case 46: { if(a0>=256||!th[a0]) return RET(-1); Thread* t=th[a0]; if(t->st!=T_SLEEP&&t->st!=T_SEMA) return RET(-1); unwait(t); t->ctx.r[2].d[0]=(u64)-1; ready(t); RET(a0); break; }
  case 47: return RET(g_tid>=0&&th[g_tid]->st==T_RUN?g_tid:0);
  case 48: case 49: { int id=a0?(int)a0:g_tid; if(id<0||id>255||!th[id]) return RET(-1); Thread* t=th[id]; int st=t->st==T_RUN?1:t->st==T_READY?2:(t->st==T_SLEEP||t->st==T_SEMA)?4:t->st==T_DORMANT?16:0; if(t->susp) st|=8;
      if(a1){ u32* p=(u32*)eep(a1); p[0]=st; p[1]=t->entry; p[2]=t->stack; p[3]=t->size; p[4]=t->gp; p[5]=t->ipri; p[6]=t->pri; p[9]=t->st==T_SLEEP?1:t->st==T_SEMA?2:0; p[10]=t->sema; p[11]=t->wake; } return RET(st); }
  case 50: { Thread* t=th[g_tid]; RET(g_tid); if(t->wake>0){ t->wake--; return; } t->st=T_SLEEP; schedule(); rearm(); return; }
  case 51: case 52: { if(a0>=256||!th[a0]||th[a0]->st<=T_DORMANT||(int)a0==g_tid&&!in) return RET(-1); Thread* t=th[a0]; RET(a0); if(t->st==T_SLEEP) ready(t); else t->wake++; break; }
  case 53: case 54: { int id=a0?a0:g_tid; if(!th[id]) return RET(-1); r=th[id]->wake; th[id]->wake=0; return RET(r); }
  case 55: case 56: { if(a0>=256||!th[a0]) return RET(-1); Thread* t=th[a0]; t->susp=true; if(t->st==T_READY) unready(t); RET(a0); if((int)a0==g_tid&&!g_inirq){ t->st=T_READY; schedule(); rearm(); } return; }
  case 57: case 58: { if(a0>=256||!th[a0]||!th[a0]->susp) return RET(-1); th[a0]->susp=false; RET(a0); if(th[a0]->st==T_READY) ready(th[a0]); break; }
  case 60: { u32 sp=a1==0xffffffffu?0x2000000-a2:a1; Thread* t=th[g_tid]; t->gp=a0; t->stack=sp; t->size=a2; u32 top=(sp+a2-0x2a0)&~15u; g_heap_end=sp; return RET((s32)top); }
  case 61: { u32 e=a1==0xffffffffu?g_heap_end:a0+a1; g_heap_end=e; return RET((s32)e); }
  case 62: return RET((s32)g_heap_end);
  case 64: { u32* p=(u32*)eep(a0); for(int i=1;i<256;i++) if(!se[i].used){ se[i]=Sema{}; se[i].used=true; se[i].max=p[1]; se[i].count=p[2]; se[i].attr=p[4]; se[i].opt=p[5]; return RET(i); } return RET(-1); }
  case 65: { if(a0>=256||!se[a0].used) return RET(-1); auto w=se[a0].wait; se[a0].wait.clear(); se[a0].used=false; for(int id:w){ th[id]->sema=-1; th[id]->ctx.r[2].d[0]=(u64)-1; ready(th[id]); } RET(a0); break; }
  case 66: case 67: { if(a0>=256||!se[a0].used) return RET(-1); RET(a0); if(!se[a0].wait.empty()){ int id=se[a0].wait.front(); se[a0].wait.pop_front(); th[id]->sema=-1; ready(th[id]); } else if(se[a0].count<se[a0].max||se[a0].max<=0) se[a0].count++; break; }
  case 68: { if(a0>=256||!se[a0].used) return RET(-1); RET(a0); if(se[a0].count>0){ se[a0].count--; return; } if(g_inirq) fatal("WaitSema inside an interrupt handler"); Thread* t=th[g_tid]; t->st=T_SEMA; t->sema=a0; se[a0].wait.push_back(g_tid); schedule(); rearm(); return; }
  case 69: case 70: if(a0<256&&se[a0].used&&se[a0].count>0){ se[a0].count--; return RET(a0); } return RET(-1);
  case 71: case 72: { if(a0>=256||!se[a0].used) return RET(-1); u32* p=(u32*)eep(a1); p[0]=se[a0].count; p[1]=se[a0].max; p[2]=0; p[3]=(u32)se[a0].wait.size(); p[4]=se[a0].attr; p[5]=se[a0].opt; return RET(a0); }
  case 74: g_osd=*(u32*)eep(a0); return RET(0);
  case 75: *(u32*)eep(a0)=g_osd; return RET(0);
  case 110: case 111: if(a0) memset(eep(a0),0,a1&0xff); return RET(0);
  case 90: memmove(eep(a0),eep(a1),a2); return RET(0);        // kernel-side copy installed by libkernel's patches
  case 91: return RET(0);                                     // address lookup used only to feed SetSyscall, which is not needed here
  case 100: case 104: case 98: case 97: case 96: return RET(0);
  case 107: return RET(0);
  case 112: return RET((s64)g_imr);
  case 113: { u64 o=g_imr; g_imr=U64(4); return RET((s64)o); }
  case 115: g_vsf[0]=a0; g_vsf[1]=a1; return RET(0);
  case 116: VLOG(1,"SetSyscall(%d,%08x) handled natively\n",a0,a1); return RET(0);
  case 118: return RET(-1);                                    // SIF transfers complete at once
  case 119: sif_setdma(a0,(int)a1); return RET(1);
  case 120: sif0_rearm(); return RET(0);
  case 121: sif_setreg(a0,a1); return RET(0);
  case 122: return RET((s32)sif_getreg(a0));
  case 124: return RET(-1);                                    // no debugger attached
  case 127: return RET(0x2000000);
  case 130: case 131: return RET(0);
  default: fatal("unhandled kernel call %d at %08x (args %x %x %x %x %x, ra %08x)",S32(3),pc,a0,a1,a2,a3,t0,U32(31));
  }
  if(g_ie&&!g_inirq&&!in){ preempt(); rearm(); } else if(g_resched){ g_next=now()-1; c->cyc=-1; }
}
void kernel_boot(u32 entry){
  for(auto& e:ev_time) e=INT64_MAX;
  ev_fn[EV_VBL_START]=on_vbl_start; ev_fn[EV_VBL_END]=on_vbl_end; ev_fn[EV_ALARM]=on_alarm;
  for(EE* q:{&g_idlectx,&g_irq}){ q->vf[0].f[3]=1.0f; q->vr=0x3f800000; }   // VU0 constant register, shared by every context
  _mm_setcsr(0xffc0); g_idle=ConvertThreadToFiberEx(nullptr,FIBER_FLAG_FLOAT_SWITCH);
  g_cur=&g_idlectx; g_next=0; g_cur->cyc=0; ev_time[EV_VBL_START]=vbl_time(1); ev_time[EV_SPU]=64*SPU_CYC;
  Thread* t=th[1]=(Thread*)_aligned_malloc(sizeof(Thread),16); new(t) Thread; t->id=1; t->entry=entry; t->ipri=0; t->stack=0x1f00000; t->size=0x8000; t->gp=0;
  start(t,0); schedule(); }
// The game's own debug output: arguments follow the EE convention (a1-a3, t0-t3, then the stack).
void ee_trace_printf(EE* c){ std::string o; const char* f=(const char*)eep(U32(4)&0x1ffffff); int k=5; auto arg=[&]{ u64 v=k<12?U64(k):*(u64*)eep(U32(29)+(k-12)*8); k++; return v; };
  while(*f){ if(*f!='%'){ o+=*f++; continue; } std::string s="%"; f++; while(*f&&!isalpha((u8)*f)&&*f!='%') s+=*f++; while(*f=='l'||*f=='h') f++; char t=*f?*f++:0; char b[300]; if(t=='%') o+='%'; else if(t=='s'){ s+=t; snprintf(b,300,s.c_str(),(char*)eep((u32)arg()&0x1ffffff)); o+=b; } else if(strchr("feg",t)){ s+=t; double v; u64 q=arg(); memcpy(&v,&q,8); snprintf(b,300,s.c_str(),v); o+=b; } else { s+=t; snprintf(b,300,s.c_str(),(u32)arg()); o+=b; } }
  while(!o.empty()&&(o.back()=='\n'||o.back()=='\r')) o.pop_back(); if(!o.empty()){ logmsg("[game] %s\n",o.c_str()); void bot_event(const std::string&); bot_event(o); } }
// Debug aid: report when a guest word changes. PR2_WATCH=hexaddr
void ee_watch(const char* where){ static u32 a=[]{ const char* e=getenv("PR2_WATCH"); return e?(u32)strtoul(e,nullptr,16):0u; }(); static u32 old; if(!a) return; u32 v=*(u32*)eep(a); if(v!=old){ logmsg("[watch] %08x: %08x -> %08x at %s, field %llu, thread %d ra %08x sp %08x\n",a,old,v,where,g_field,g_tid,g_cur?g_cur->r[31].w[0]:0,g_cur?g_cur->r[29].w[0]:0); old=v; } }
