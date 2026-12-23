// VU1 entry points used by VIF1.
#include "hw.h"
#include "vu1_rt.h"
alignas(16) u8 vu1_mem[0x4000+64]; u32 vu1_top,vu1_itop; VU1State vu1s; void vu1_program(u32); extern const u32 vu1_code_hash,vu1_code_len;
static u32 micro[0x1000]; static bool dirty=true;
void vu1_check_program(u32 a,const u32* w,u32 n){ if(memcmp(micro+a*2,w,n*4)){ memcpy(micro+a*2,w,n*4); dirty=true; } }
void vu1_run(u32 pc){ if(dirty){ u32 h=0; for(u32 i=0;i<vu1_code_len;i++) h+=(i+1)*(micro[i*2]*31+micro[i*2+1]); if(h!=vu1_code_hash) fatal("the VU1 program in memory differs from the recompiled one"); dirty=false; } VLOG(2,"vu1 run %x top %x itop %x\n",pc,vu1_top,vu1_itop); vu1_program(pc==0xffffffffu?vu1s.pc:pc); }
void vu1_init(){}
