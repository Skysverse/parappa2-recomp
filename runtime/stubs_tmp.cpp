// TEMPORARY boot scaffolding; each entry here is listed in PROGRESS.md and goes away as the real unit lands.
#include "hw.h"
#include "sif.h"
#include <windows.h>
u8 vu1_mem[0x4000+64]; u32 vu1_top,vu1_itop; void vu1_run(u32){} void vu1_check_program(u32,const u32*,u32){} void vu1_init(){}
void gs_write(u32,u64){} void gs_image(const u8*,u32){} void gs_readback(u8* p,u32 n){ memset(p,0,n); } void gs_init(){} void gs_setcrt(int,int,int){}
static u64 pr[32]; extern u32 gs_csr_vs; void gs_priv_w(u32 a,u64 v){ if((a&0xfff8)==0x1000){ if(v&8) gs_csr_vs=0; return; } } u64 gs_priv_r(u32 a){ return (a&0xfff8)==0x1000?((u64)gs_csr_field<<13)|(gs_csr_vs<<3)|0x551b0000u|0x4000:0; }
void ipu_w32(u32,u32){} u32 ipu_r32(u32){ return 0; } u64 ipu_r64(u32){ return 0; } void ipu_infifo(const u8*,u32){} void ipu_dma_try(){} void ipu_out_start(){}
void pad_poll(int p,PadState& s){ s.connected=p==0; s.lx=s.ly=s.rx=s.ry=128; }
#include "spu2.h"
#include <cstdio>
void iop_init(); static FILE* wav; static void on_spu(s64 t){ s16 b[128]; spu2_run(64,b); if(wav) fwrite(b,4,64,wav); ev_time[EV_SPU]=t+64*6144; }
static u64 maxf=600; void host_vsync(){ pad_vblank(); if(g_field%60==0) logmsg("field %llu\n%s",g_field,g_verbose?dump_threads().c_str():""); if(g_field>=maxf) quit(0); }
void quit(int c){ fflush(stdout); TerminateProcess(GetCurrentProcess(),c); __builtin_unreachable(); }
int main(int n,char** v){ if(n<2) return 1; if(n>2) g_verbose=atoi(v[2]); if(n>3) maxf=atoi(v[3]); mem_init(); ee_table_init(); hw_init(); if(!disc_open(v[1])) fatal("cannot open the disc image"); auto e=disc_file("SCUS_971.67"); u32 ph; memcpy(&ph,&e[28],4); for(int i=0;i<2;i++){ u32 p[8]; memcpy(p,&e[ph+i*32],32); memcpy(eep(p[2]),&e[p[1]],p[4]); } sif_init(); iop_init(); iop_reset(); ev_fn[EV_SPU]=on_spu; if(getenv("PR2_PCM")) wav=fopen("audio.pcm","wb"); kernel_boot(0x100008); }
