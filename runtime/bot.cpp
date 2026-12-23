// Test player (PR2_BOT=1): reads the line the game is about to judge and presses the pad buttons on time through the normal input path.
// It never writes to guest memory. PR2_BOT_OFFSET shifts every press by a number of song ticks (96 per beat) to probe the timing windows.
#include "ee_core.h"
#include "config.h"
#include <cstdlib>
#include <set>
#include <tuple>
static u32 g(u32 a){ return a>=0x100000&&a<0x2000000?*(u32*)eep(a&~3u):0; }
bool bot_on=getenv("PR2_BOT")!=nullptr;
u16 bot_buttons(){ static const int off=getenv("PR2_BOT_OFFSET")?atoi(getenv("PR2_BOT_OFFSET")):0; static u64 hold[8]; static std::set<std::tuple<u32,u32,u32>> done; static u32 lastbase=0; static s64 lastscore=-1; static const int key[7]={-1,B_TRIANGLE,B_CIRCLE,B_CROSS,B_SQUARE,B_L1,B_R1}; static u32 prevt[5];
  for(u32 i=0;i<5;i++){ u32 p=0x1c4d040+i*0xed4; u32 fl=g(p); if(!(fl&1)||(fl&0x9e)) continue; u32 ply=g(p+0x10); if(!ply||g(ply+8)!=0) continue; u32 tbl=g(p+0xc44); s32 idx=(s32)g(p+0xc48); u32 df=g(0x189624); if(!tbl||df>4) continue; u32 cnt=g(tbl+df*8+8),recs=g(tbl+df*8+0xc); u32 tm=g(g(p+0xeb0)*0x2c+g(p+8)+0xc),base=g(p+0xc40); s32 rel=(s32)(tm-base); if(base!=lastbase){ done.clear(); lastbase=base; }
    s32 step=(s32)(tm-prevt[i]); prevt[i]=tm; if(step<0||step>12) step=3;
    for(s32 n=idx<0?0:idx;n<(s32)cnt&&n<(idx<0?0:idx)+2;n++){ u32 rec=recs+(u32)n*0x34; if(g(rec)!=g(p+4)) continue; u32 nt=g(rec+4),tp=g(rec+8); for(u32 k=0;k<nt&&k<64;k++){ u32 t=tp+k*0x38; int kc=(s16)g(t+4); if(kc<1||kc>6) continue; s32 due=(s32)g(rec+0x14)+(s32)g(t)+off; if(rel+step>=due&&rel<=due+12&&!done.count({base,(u32)n,k})){ done.insert({base,(u32)n,k}); hold[kc]=g_field+2; VLOG(1,"[bot] line %d tap %u %s due %d at %d\n",n,k,btn_name[key[kc]],due,rel); } } }
    s64 sc=(s64)(g(ply+0x20)|(u64)g(ply+0x24)<<32); if(sc!=lastscore){ VLOG(1,"[score] field %llu total %lld (last line %+d) level %d\n",g_field,(long long)sc,(s32)g(ply+0x18),(s32)g(ply+4)); lastscore=sc; } }
  u16 m=0; for(int k=1;k<7;k++) if(hold[k]>g_field) m|=(u16)(1u<<key[k]); return m; }
