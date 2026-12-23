// Test player (PR2_BOT=1): reads the line the game is about to judge and presses the pad buttons on time through the normal input path.
// It never writes to guest memory unless PR2_RANK is set. PR2_BOT_OFFSET shifts every press by a number of song ticks (96 per beat) to probe the timing windows.
#include "ee_core.h"
#include "config.h"
#include <cstdlib>
#include <set>
#include <vector>
#include <algorithm>
#include <tuple>
#include <string>
static u32 g(u32 a){ return a>=0x100000&&a<0x2000000?*(u32*)eep(a&~3u):0; }
bool bot_on=getenv("PR2_BOT")!=nullptr; static const bool watch=bot_on&&*getenv("PR2_BOT")=='2';     // PR2_BOT=2 only logs the score, for replays
static const u64 auto_from=getenv("PR2_AUTO")?strtoull(getenv("PR2_AUTO"),nullptr,10):~0ull; static u64 scene_at=0,song_at=0,end_at=0,menu_at=0,saved_at=0,load_at=0; static int songs=0; [[noreturn]] void quit(int);
u16 bot_auto(); u16 bot_buttons(){ static const int off=getenv("PR2_BOT_OFFSET")?atoi(getenv("PR2_BOT_OFFSET")):0; static u64 hold[8]; static std::set<std::tuple<u32,u32,u32>> done; static u32 lastbase=0; static s64 lastscore=-1; static const int key[7]={-1,B_TRIANGLE,B_CIRCLE,B_CROSS,B_SQUARE,B_L1,B_R1}; static u32 prevt[5]; struct X{ u32 slot,base; s32 at; int kc; }; static std::vector<X> extra;
  if(watch){ static s64 was[5]={-1,-1,-1,-1,-1}; for(u32 i=0;i<5;i++){ const u32 p=0x1c4d040+i*0xed4,ply=g(p+0x10); if(!(g(p)&1)||!ply) continue; const s64 sc=(s64)(g(ply+0x20)|(u64)g(ply+0x24)<<32); if(sc!=was[i]){ logmsg("[score] field %llu slot %u total %lld\n",g_field,i,(long long)sc); was[i]=sc; } } return 0; }
  for(u32 i=0;i<5;i++){ u32 p=0x1c4d040+i*0xed4; u32 fl=g(p); if(!(fl&1)||(fl&0x9e)) continue; u32 ply=g(p+0x10); if(!ply||g(ply+8)!=0) continue; u32 tbl=g(p+0xc44); s32 idx=(s32)g(p+0xc48); u32 df=g(0x189624); if(!tbl||df>4) continue; u32 cnt=g(tbl+df*8+8),recs=g(tbl+df*8+0xc); u32 tm=g(g(p+0xeb0)*0x2c+g(p+8)+0xc),base=g(p+0xc40); s32 rel=(s32)(tm-base); if(base!=lastbase){ done.clear(); lastbase=base; }
    s32 step=(s32)(tm-prevt[i]); prevt[i]=tm; if(step<0||step>12) step=3;
    for(s32 n=idx<0?0:idx;n<(s32)cnt&&n<(idx<0?0:idx)+2;n++){ u32 rec=recs+(u32)n*0x34; if(g(rec)!=g(p+4)) continue; u32 nt=g(rec+4),tp=g(rec+8); for(u32 k=0;k<nt&&k<64;k++){ u32 t=tp+k*0x38; int kc=(s16)g(t+4); if(kc<1||kc>6) continue; s32 due=(s32)g(rec+0x14)+(s32)g(t)+off; if(rel+step>=due&&rel<=due+12&&!done.count({base,(u32)n,k})){ done.insert({base,(u32)n,k}); hold[kc]=g_field+2; { static const int fr=getenv("PR2_BOT_FREE")?atoi(getenv("PR2_BOT_FREE")):0; static const int cnt=getenv("PR2_BOT_FREE_N")?atoi(getenv("PR2_BOT_FREE_N")):1,alt=getenv("PR2_BOT_FREE_KEY")?atoi(getenv("PR2_BOT_FREE_KEY")):0; if(fr<0){ static u32 rs=(u32)-fr*7919u; auto rnd=[&](u32 n){ rs=rs*1664525u+1013904223u; return (rs>>12)%n; }; static const int grid=getenv("PR2_BOT_GRID")?atoi(getenv("PR2_BOT_GRID")):24,pct=cnt>1?cnt:50; s32 end=k+1<nt?(s32)g(rec+0x14)+(s32)g(t+0x38):due+96; std::string pat; for(s32 q=due+grid;q<=end-grid+4;q+=grid) if((int)rnd(100)<pct){ int key2=rnd(100)<(u32)alt?1+(int)rnd(6):kc; extra.push_back({i,base,q,key2}); pat+=" "+std::to_string(q-(s32)g(rec+0x14))+":"+std::to_string(key2); } VLOG(1,"[free] base %u line %d tap %u at %d key %d +%s\n",base,n,k,due-(s32)g(rec+0x14),kc,pat.c_str()); }
      else if(fr) for(int e=1;e<=cnt;e++) extra.push_back({i,base,due+fr*e,alt?(kc-1+alt*e)%6+1:kc}); } VLOG(1,"[bot] f%llu line %d tap %u %s due %d at %d step %d base %u slot %u\n",g_field,n,k,btn_name[key[kc]],due,rel,step,base,i); } } }
    for(size_t e=0;e<extra.size();){ auto& x=extra[e]; if(x.slot!=i){ e++; continue; } if(x.base!=base||rel>x.at+24){ extra.erase(extra.begin()+(long long)e); continue; } if(rel+step>=x.at){ if(hold[x.kc]<=g_field) hold[x.kc]=g_field+2; extra.erase(extra.begin()+(long long)e); continue; } e++; }   // PR2_BOT_FREE=ticks: improvise by repeating each button that much later, which earns the Cool rank
    { static const char* e=getenv("PR2_RANK"); static u64 at=0; static int rk=0; static bool init=[]{ if(e) sscanf(e,"%llu:%d",&at,&rk); return true; }(); (void)init; if(at&&g_field>=at){ logmsg("TEST: rank %d -> %d in field %llu\n",(int)g(ply+4),rk,g_field); *(u32*)eep(ply+4)=(u32)rk; at=0; } }   // PR2_RANK=field:rank sets the rank once, to reach rank-dependent scenes
    s64 sc=(s64)(g(ply+0x20)|(u64)g(ply+0x24)<<32); if(sc!=lastscore){ VLOG(1,"[score] field %llu total %lld (last line %+d) level %d target %d\n",g_field,(long long)sc,(s32)g(ply+0x18),(s32)g(ply+4),(s32)g(p+0xd80)); lastscore=sc; } }
  { static u32 lt=0; static u64 lf=0; static int upd=0; u32 t=0; for(u32 i=0;i<5;i++){ u32 p=0x1c4d040+i*0xed4; if((g(p)&1)&&!(g(p)&2)) t+=g(g(p+0xeb0)*0x2c+g(p+8)+0xc); } if(t!=lt){ upd++; lt=t; } if(g_field>=lf+300){ extern u64 vu_busy_total,vu_runs; if(upd>20) VLOG(1,"[rate] fields %llu-%llu: %d game updates in %llu fields, VU1 busy %.0f%%, %.0f programs per update\n",lf,g_field,upd,g_field-lf,vu_busy_total*100.0/(4920115.0*(g_field-lf)),(double)vu_runs/upd); vu_busy_total=vu_runs=0; lf=g_field; upd=0; } }
  { static u64 ls=0; static s64 seen=-2; if(lastscore!=seen){ seen=lastscore; ls=g_field; } if(auto_from!=~0ull&&song_at&&!scene_at&&g_field>std::max({ls,song_at,auto_from})+(songs>=2?9500:3600)){ logmsg("[auto] gave up: no progress since field %llu\n",ls); quit(5); } }
  u16 m=bot_auto(); for(int k=1;k<7;k++) if(hold[k]>g_field) m|=(u16)(1u<<key[k]); return m; }

// PR2_AUTO=field: from that field on, also handle everything around a song: START through scenes, then the save dialog after the song.
// Driven only by the game's own debug messages. Quits a little after the save is complete.

void bot_event(const std::string& m){ if(m.find("time job change!!!")!=m.npos){ scene_at=0; menu_at=0; song_at=g_field; } else if(m.find("P3STR INIT REQ OUT")!=m.npos) scene_at=g_field;   // only scenes open a movie stream, just after the change
  else if(m.find("end end end")!=m.npos){ end_at=g_field; songs++; song_at=0; if(g_field>=auto_from) logmsg("[auto] song %d ended in field %llu\n",songs,g_field); } else if(m.find("intg exit")!=m.npos){ load_at=g_field; if(end_at&&g_field>=auto_from){ scene_at=0; menu_at=g_field; } } }
void bot_saved(){ if(menu_at&&!saved_at){ saved_at=g_field; logmsg("[auto] saved in field %llu\n",g_field); } }
u16 bot_auto(){ if(g_field<auto_from) return 0; auto at=[](u64 t,u64 d){ return g_field>=t+d&&g_field<t+d+4; }; if(saved_at&&g_field>saved_at+240) quit(0);
  static const bool watch=getenv("PR2_WATCH_END")!=nullptr;   // let the scenes after the last song play out
  if(scene_at&&!(watch&&end_at&&songs>=1)&&g_field>scene_at+50&&(g_field-scene_at)%130<4) return 1u<<B_START;
  if(menu_at&&!saved_at){ u64 t=menu_at+260; if(at(t,0)||at(t,200)||at(t,600)||at(t,760)) return 1u<<B_CROSS; for(int i=0;i<8;i++) if(at(t,340+(u64)i*16)) return 1u<<B_RIGHT; } return 0; }
