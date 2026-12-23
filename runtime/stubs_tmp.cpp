// TEMPORARY boot scaffolding; each entry here is listed in PROGRESS.md and goes away as the real unit lands.
#include "hw.h"
#include "sif.h"
#include <windows.h>

void pad_poll(int p,PadState& s){ s.connected=p==0; s.lx=s.ly=s.rx=s.ry=128; }
#include "spu2.h"
#include "gs.h"
#include <cstdio>
void iop_init(); static FILE* wav; static void on_spu(s64 t){ s16 b[128]; spu2_run(64,b); if(wav) fwrite(b,4,64,wav); ev_time[EV_SPU]=t+64*6144; }
static void shot(){ static GsPicture p; gs_picture(p); char n[64]; snprintf(n,64,"f%05llu.bmp",g_field); FILE* f=fopen(n,"wb"); int h=p.h*2; u32 sz=p.w*h*4; u8 hd[54]={'B','M'}; *(u32*)(hd+2)=54+sz; *(u32*)(hd+10)=54; *(u32*)(hd+14)=40; *(s32*)(hd+18)=p.w; *(s32*)(hd+22)=-h; *(u16*)(hd+26)=1; *(u16*)(hd+28)=32; fwrite(hd,1,54,f); for(int y=0;y<h;y++) for(int x=0;x<p.w;x++){ u32 c=p.px[(y/2)*p.w+x]; u32 o=(c&0xff00)|(c>>16&255)|(c&255)<<16; fwrite(&o,4,1,f); } fclose(f); }
void gs_dump_flush(); void gs_own_flush(); static u64 maxf=600; void host_vsync(){ gs_dump_flush(); gs_own_flush(); static int every=getenv("PR2_SHOT")?atoi(getenv("PR2_SHOT")):0; static u64 from=getenv("PR2_SHOT_FROM")?atoi(getenv("PR2_SHOT_FROM")):0; if(every&&g_field>=from&&g_field%every==0) shot(); if(g_field%300==0) logmsg("gs prims %llu pixels %llu uploads %llu\n",gs_stats.prims,gs_stats.pixels,gs_stats.uploads);  pad_vblank(); if(g_field%60==0) logmsg("field %llu\n%s",g_field,g_verbose?dump_threads().c_str():""); if(g_field>=maxf) quit(0); }
void quit(int c){ fflush(stdout); TerminateProcess(GetCurrentProcess(),c); __builtin_unreachable(); }
void crash_init(); int main(int n,char** v){ crash_init(); if(n<2) return 1; if(n>2) g_verbose=atoi(v[2]); if(n>3) maxf=atoi(v[3]); mem_init(); ee_table_init(); hw_init(); gs_init(); if(!disc_open(v[1])) fatal("cannot open the disc image"); auto e=disc_file("SCUS_971.67"); u32 ph; memcpy(&ph,&e[28],4); for(int i=0;i<2;i++){ u32 p[8]; memcpy(p,&e[ph+i*32],32); memcpy(eep(p[2]),&e[p[1]],p[4]); } sif_init(); iop_init(); iop_reset(); ev_fn[EV_SPU]=on_spu; if(getenv("PR2_PCM")) wav=fopen("audio.pcm","wb"); kernel_boot(0x100008); }
