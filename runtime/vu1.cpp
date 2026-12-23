// VU1 entry points used by VIF1.
#include "hw.h"
#include "vu1_rt.h"
#include "prof.h"
#include <algorithm>
alignas(16) u8 vu1_mem[0x4000+64]; u32 vu1_top,vu1_itop; VU1State vu1s; void vu1_program(u32); extern const u32 vu1_code_hash,vu1_code_len;
int dbg_vu=getenv("PR2_DBG")?atoi(getenv("PR2_DBG")):0; static u32 micro[0x1000]; static bool dirty=true;
void vu1_check_program(u32 a,const u32* w,u32 n){ if(memcmp(micro+a*2,w,n*4)){ memcpy(micro+a*2,w,n*4); dirty=true; } }
void vu1_run(u32 pc){ if(dirty){ u32 h=0; for(u32 i=0;i<vu1_code_len;i++) h+=(i+1)*(micro[i*2]*31+micro[i*2+1]); if(h!=vu1_code_hash) fatal("the VU1 program in memory differs from the recompiled one"); dirty=false; } VLOG(2,"vu1 run %x top %x itop %x\n",pc,vu1_top,vu1_itop); { static s64 want=getenv("PR2_VUDUMP")?atoll(getenv("PR2_VUDUMP")):-1; static int n=0; if(want>=0&&(s64)g_field==want&&n<3){ n++; logmsg("[vu1] entry %x top %x itop %x\n",pc,vu1_top,vu1_itop); auto row=[](int a){ float* f=(float*)(vu1_mem+a*16); u32* u=(u32*)f; logmsg("   %03x: %12g %12g %12g %12g   %08x %08x %08x %08x\n",a,f[0],f[1],f[2],f[3],u[0],u[1],u[2],u[3]); }; for(int a=0;a<40;a++) row(a); logmsg("  input\n"); for(u32 a=vu1_top;a<vu1_top+12;a++) row(a&0x3ff); } }
  // Undrawn fields of a navigation test: reuse the known length and end address of a program instead of running it.
  static const bool nav=getenv("PR2_DRAW_NEAR")||getenv("PR2_NAV_UNTIL"); static struct { u32 end,cyc; bool ok; } known[0x800]; u32 at=(pc==0xffffffffu?vu1s.pc:pc)&0x7ff; static const u64 navto=getenv("PR2_NAV_UNTIL")?strtoull(getenv("PR2_NAV_UNTIL"),nullptr,10):~0ull; if(nav&&g_field<navto&&known[at].ok&&!gs_drawing()){ vu1s.pc=known[at].end; vif1_busy_for(known[at].cyc); return; }
  Prof pf(P_VU); vu1_program(pc==0xffffffffu?vu1s.pc:pc); vif1_busy_for(vu1s.cycles); if(nav) known[at]={vu1s.pc,known[at].ok?std::min(known[at].cyc,vu1s.cycles):vu1s.cycles,true}; }   // the shortest run seen, so skipping never slows the game down
void vu1_init(){}
