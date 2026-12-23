// SIF command/RPC link between the recompiled EE program and the IOP side, plus native disc, pad, memory card and loader services.
#include "sif.h"
#include "hw.h"
#include <windows.h>
#include <algorithm>
#include <map>
#include <deque>
#include <filesystem>
#include <cstdio>
namespace fs=std::filesystem;
u8 iop_ram[IOP_RAM+64];
// ---- delayed work on the event clock
struct Job{ s64 t; u64 n; std::function<void()> f; }; static std::vector<Job> jobs; static u64 jobn;
static void jobs_arm(){ s64 m=INT64_MAX; for(auto& j:jobs) m=std::min(m,j.t); ev_time[EV_SIF]=INT64_MAX; if(m!=INT64_MAX) ev_at(EV_SIF,m); }
void sif_after(s64 d,std::function<void()> f){ jobs.push_back({now()+std::max<s64>(d,1),jobn++,std::move(f)}); jobs_arm(); }
static void on_jobs(s64 t){ for(;;){ int b=-1; for(int i=0;i<(int)jobs.size();i++) if(jobs[i].t<=t&&(b<0||jobs[i].t<jobs[b].t||(jobs[i].t==jobs[b].t&&jobs[i].n<jobs[b].n))) b=i; if(b<0) break; auto f=std::move(jobs[b].f); jobs.erase(jobs.begin()+b); f(); } jobs_arm(); }
// ---- registers and IOP -> EE commands
static std::map<u32,u32> sreg; static u32 ee_cmdbuf; static bool armed=true; static std::deque<std::vector<u8>> outq; constexpr u32 IOP_CMDBUF=0x1ff000;
u32 sif_getreg(u32 r){ if(r==2) return IOP_CMDBUF; if(r==4) return 0x70000|sreg[4]; return sreg[r]; }
void sif_setreg(u32 r,u32 v){ sreg[r]=v; }
static void pump(){ if(!armed||outq.empty()||!ee_cmdbuf) return; auto p=std::move(outq.front()); outq.pop_front(); memcpy(eep(ee_cmdbuf&0x1ffffff),p.data(),p.size()); armed=false; dmac_raise(5); }
void sif0_rearm(){ armed=true; sif_after(200,pump); }
void sif_send_cmd(u32 cid,const void* pkt,u32 size){ std::vector<u8> v((u8*)pkt,(u8*)pkt+size); u32* h=(u32*)v.data(); h[0]=size; h[1]=0; h[2]=cid; outq.push_back(std::move(v)); pump(); }
// ---- RPC
struct Server{ RpcFn fn; std::function<void(u32,u32,u32)> iop; u32 buf; }; static std::map<u32,Server> servers; static u32 nbuf=0x1d0000;
void rpc_native(u32 id,RpcFn f){ servers[id]={std::move(f),nullptr,nbuf}; nbuf+=0x1000; }
void rpc_iop(u32 id,u32,u32 buf,std::function<void(u32,u32,u32)> d){ servers[id]={nullptr,std::move(d),buf}; }
struct Call{ u32 pkt,client,recv,rsize,mode; }; static std::map<u32,Call> calls; static u32 calln=1;
static void finish(const Call& c){ u32 p[16]={}; p[5]=c.pkt; p[7]=c.client; p[8]=0x8000000a; if(c.mode) sif_send_cmd(0x80000008,p,64); else { u32* q=(u32*)eep(c.pkt&0x1ffffff); q[4]=0; q[6]=0; } }   // no reply wanted: the IOP releases the caller's packet by DMA
void rpc_iop_reply(u32 rec,u32 src){ auto it=calls.find(rec); if(it==calls.end()) fatal("reply to an unknown RPC call"); Call c=it->second; calls.erase(it); if(c.rsize&&src) memcpy(eep(c.recv&0x1ffffff),iop_ram+(src&(IOP_RAM-1)),c.rsize); finish(c); }
static void on_cmd(const u32* p){ u32 cid=p[2]; VLOG(2,"sif cmd %08x\n",cid);
  switch(cid){
  case 0x80000000: ee_cmdbuf=p[4]; break;
  case 0x80000002: if(p[3]==0) ee_cmdbuf=p[4]; else { u32 r[6]={0,0,0,0,0,1}; sif_send_cmd(0x80000001,r,24); } break;
  case 0x80000003: logmsg("[IOP] reset: %s\n",(const char*)(p+6)); outq.clear(); calls.clear(); iop_reset(); armed=true; break;
  case 0x80000009: { u32 r[16]={}; r[5]=p[5]; r[7]=p[7]; r[8]=0x80000009; auto it=servers.find(p[8]); if(it!=servers.end()){ r[9]=0x100000|(u32)std::distance(servers.begin(),it)<<4|0x1; r[9]=p[8]; r[10]=it->second.buf; } VLOG(1,"rpc bind %08x %s\n",p[8],r[9]?"ok":"(not running)"); sif_after(5000,[r]{ sif_send_cmd(0x80000008,r,64); }); break; }
  case 0x8000000a: { u32 fno=p[8],ssz=p[9]; Call c{p[5],p[7],p[10],p[11],p[12]}; auto it=servers.find(p[13]); if(it==servers.end()) fatal("RPC call to unknown server %08x",p[13]); VLOG(2,"rpc %08x fno %x send %x recv %x\n",p[13],fno,ssz,c.rsize);
      if(it->second.iop){ u32 rec=calln++; calls[rec]=c; it->second.iop(fno,ssz,rec); break; }
      std::vector<u8> out(std::max(c.rsize,64u)); s64 d=it->second.fn(fno,iop_ram+it->second.buf,ssz,out.data(),c.rsize); sif_after(d,[c,out]{ if(c.rsize) memcpy(eep(c.recv&0x1ffffff),out.data(),c.rsize); finish(c); }); break; }
  case 0x8000000c: { u32 r[16]={}; r[5]=p[5]; r[7]=p[7]; r[8]=0x8000000c; memcpy(eep(p[9]&0x1ffffff),iop_ram+(p[8]&(IOP_RAM-1)),p[10]); sif_send_cmd(0x80000008,r,64); break; }
  default: fatal("unknown SIF command %08x",cid); } }
void sif_setdma(u32 list,int n){ for(int i=0;i<n;i++){ u32* e=(u32*)eep(list+i*16); u32 src=e[0],dst=e[1]&0x1fffffff,sz=e[2]; if(dst+sz>IOP_RAM) fatal("SIF transfer outside IOP memory: %08x size %x",dst,sz);
    memcpy(iop_ram+dst,eep(src&0x1ffffff),sz); if(dst==IOP_CMDBUF){ alignas(16) u32 pk[32]={}; memcpy(pk,iop_ram+dst,std::min<u32>(sz,128)); on_cmd(pk); } } }

// ---- disc image (opened read-only)
static HANDLE hiso=INVALID_HANDLE_VALUE; static std::map<std::string,std::pair<u32,u32>> files;
void disc_read(u32 lsn,u32 n,void* d){ OVERLAPPED o={}; u64 off=(u64)lsn*2048; o.Offset=(DWORD)off; o.OffsetHigh=(DWORD)(off>>32); DWORD got; if(!ReadFile(hiso,d,n*2048,&got,&o)||got!=n*2048) fatal("disc read failed at sector %u (+%u)",lsn,n); }
static std::string up(std::string s){ for(auto& c:s){ c=(char)toupper((u8)c); if(c=='/') c='\\'; } size_t k=s.find(';'); if(k!=s.npos) s.resize(k); k=s.find(':'); if(k!=s.npos) s=s.substr(k+1); while(!s.empty()&&s[0]=='\\') s.erase(0,1); return s; }
static void walk(u32 lsn,u32 size,const std::string& path){ std::vector<u8> d((size+2047)&~2047u); disc_read(lsn,(u32)d.size()/2048,d.data()); for(u32 i=0;i<size;){ u8 r=d[i]; if(!r){ i=(i/2048+1)*2048; continue; } u32 l,s; memcpy(&l,&d[i+2],4); memcpy(&s,&d[i+10],4); std::string nm((char*)&d[i+33],d[i+32]); u8 fl=d[i+25]; i+=r; if(nm.size()==1&&nm[0]<2) continue; if(fl&2) walk(l,s,path+nm+"\\"); else files[up(path+nm)]={l,s}; } }
bool disc_open(const std::string& p){ hiso=CreateFileW(fs::path((const char8_t*)p.c_str()).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_RANDOM_ACCESS,nullptr); if(hiso==INVALID_HANDLE_VALUE) return false; u8 v[2048]; disc_read(16,1,v); if(memcmp(v+1,"CD001",5)) return false; u32 l,s; memcpy(&l,v+158,4); memcpy(&s,v+166,4); walk(l,s,""); return true; }
bool disc_find(std::string n,u32& l,u32& s){ auto it=files.find(up(n)); if(it==files.end()) return false; l=it->second.first; s=it->second.second; return true; }
std::vector<u8> disc_file(const std::string& n){ u32 l,s; if(!disc_find(n,l,s)) return {}; std::vector<u8> d((s+2047)&~2047u); disc_read(l,(u32)d.size()/2048,d.data()); d.resize(s); return d; }
static s64 cd_time(u32 sectors){ return EE_HZ/1000+(s64)sectors*2048*EE_HZ/60000000; }
// Streaming read used by the MPEG player: the drive keeps a ring of sectors filled in the background and a read takes what is there.
struct DiscStream{ bool on=false,paused=false; u32 lsn=0,max=0,have=0; s64 t=0;
  static constexpr s64 PER=(s64)(2048.0*EE_HZ/5400000);                                           // one sector at 4x DVD speed
  void fill(){ s64 n=now(); if(!on||paused||have>=max){ t=n; return; } s64 k=(n-t)/PER; if(k<=0) return; t+=k*PER; have=(u32)std::min<s64>(max,have+k); if(have==max) t=n; }
  void seek(u32 l){ lsn=l; have=0; t=now()+EE_HZ/50; }
  s32 call(u32 l,u32 n,u32 buf,u32 cmd){ fill(); switch(cmd){
    case 1: on=true; paused=false; seek(l); VLOG(1,"disc stream starts at sector %u\n",l); return 1;
    case 2: { if(!on) return 0; u32 k=std::min(n,have),d=buf&0x1ffffff; if(!k) return 0; if(d+(u64)k*2048>0x2000000) fatal("disc stream read outside memory"); disc_read(lsn,k,eep(d)); lsn+=k; have-=k; return (s32)k; }   // low half: sectors delivered, high half: error (none)
    case 3: on=false; have=0; VLOG(1,"disc stream stops at sector %u\n",lsn); return 1;
    case 4: case 9: seek(l); return 1;
    case 5: on=false; have=0; max=l; return 1;                                                   // l = ring size in sectors
    case 6: return (s32)have;
    case 7: paused=true; return 1;
    case 8: paused=false; t=now(); return 1; } fatal("disc stream command %u (%x %x %x)",cmd,l,n,buf); } };
static DiscStream dstream;

// ---- controllers: two 128-byte frames, written alternately with a rising frame counter
static struct { u32 buf; bool open; u32 frame; u8 req; } pads[2];
// Motor values arrive as two 32-byte records written alternately, each starting with a rising counter.
void pad_vblank(){ for(int p=0;p<2;p++) if(pads[p].open){ const u8* a=iop_ram+0x1f0000+p*64; const u8* v=*(const u32*)a>*(const u32*)(a+32)?a:a+32; if(*(const u32*)(v+4)) pad_rumble(p,v[12],v[13]);
    PadState s={}; pad_poll(p,s); u32 f=++pads[p].frame; u8* b=eep((pads[p].buf&0x1ffffff)+(f&1)*0x80); memset(b,0,0x80); *(u32*)(b+0x58)=f;
    if(!s.connected){ b[0x70]=0; b[0x71]=0; memset(b,0xff,32); continue; } b[0]=0; b[1]=0x79; u16 n=(u16)~s.buttons; b[2]=(u8)n; b[3]=(u8)(n>>8); b[4]=s.rx; b[5]=s.ry; b[6]=s.lx; b[7]=s.ly; memcpy(b+8,s.press,12);
    *(u32*)(b+0x60)=32; b[0x64]=3; b[0x65]=0x79; b[0x66]=3; b[0x68]=2; b[0x69]=1; b[0x6a]=2; *(u16*)(b+0x50)=4; *(u16*)(b+0x52)=7; static const u8 act[8]={1,2,0,10,1,1,1,20}; memcpy(b+0x30,act,8); b[0x70]=6; b[0x71]=0; b[0x72]=1; b[0x79]=0xff; b[0x7a]=0xff; b[0x7b]=3; b[0x7c]=0; } }
static s64 pad_rpc(u32,const u8* in,u32 n,u8* out,u32 on){ const u32* a=(const u32*)in; u32* r=(u32*)out; memcpy(out,in,std::min(n,on)); switch(a[0]){ case 1: if(a[1]<2&&a[2]==0){ pads[a[1]]={a[4],true,0,0}; r[3]=1; } else r[3]=0; r[5]=0x1f0000+a[1]*64; break; case 0xe: if(a[1]<2) pads[a[1]].open=false; r[3]=1; break; case 6: case 8: r[5]=1; break; case 0xa: r[4]=1; break; case 0xb: r[7]=1; break; case 0xc: r[3]=2; break; case 0xd: r[3]=1; break; case 0xf: case 0x10: r[3]=1; break; case 0x12: r[3]=0x040a; break; case 0x14: r[2]=1; break; default: fatal("pad service call %x",a[0]); } return 20000; }

// ---- memory cards: port 0 is a folder on the host, port 1 is empty
std::string g_savedir="saves"; static FILE* mcf[16]; static bool mcw[16]; static std::string mccwd;
static fs::path mcpath(const char* n){ std::string s=n; if(!s.empty()&&s[0]!='/') s=mccwd+"/"+s; std::string o; for(char c:s) if(c!=':'&&c!='\\'&&(u8)c>=32) o+=c; fs::path p=fs::path(g_savedir); size_t i=0; while(i<o.size()){ size_t j=o.find('/',i); if(j==o.npos) j=o.size(); std::string k=o.substr(i,j-i); if(!k.empty()&&k!="."&&k!="..") p/=k; i=j+1; } return p; }
static void mctime(u8* d,fs::file_time_type t){ FILETIME ft; auto q=t.time_since_epoch().count(); ft.dwLowDateTime=(DWORD)q; ft.dwHighDateTime=(DWORD)((u64)q>>32); SYSTEMTIME s; FileTimeToSystemTime(&ft,&s); d[1]=(u8)s.wSecond; d[2]=(u8)s.wMinute; d[3]=(u8)s.wHour; d[4]=(u8)s.wDay; d[5]=(u8)s.wMonth; *(u16*)(d+6)=s.wYear; }
static bool wild(const char* p,const char* s){ if(!*p) return !*s; if(*p=='*') return wild(p+1,s)||(*s&&wild(p,s+1)); return *s&&(*p=='?'||toupper((u8)*p)==toupper((u8)*s))&&wild(p+1,s+1); }
static bool wrote=false;
static s64 mc_rpc(u32 f,const u8* in,u32,u8* out,u32){ const u32* a=(const u32*)in; s32& r=*(s32*)out; r=0; std::error_code ec; const char* nm=(const char*)in+0x14; VLOG(1,"mc fno %x port %d '%s'\n",f,f==2||f>=0xc&&f<=0x12?a[0]:a[1],f==2||f==0xc||f==0xd||f==0xe||f==0xf||f==0x12?nm:"");
  auto fd=[&]{ return a[0]<16?mcf[a[0]]:nullptr; };
  switch(f){
  case 0xfe: ((u32*)out)[1]=0x20e; ((u32*)out)[2]=0x20e; fs::create_directories(g_savedir,ec); break;
  case 1: { u32* q=(u32*)eep(a[7]&0x1ffffff); if(a[1]==0){ q[0]=2; q[1]=7800; q[0x24]=1; r=0; } else { q[0]=0; q[1]=0; q[0x24]=0; r=-10; } break; }
  case 2: { if(a[0]){ r=-10; break; } auto p=mcpath(nm); u32 m=a[2]; if(m&0x40){ if(fs::exists(p,ec)) r=-4; else r=fs::create_directory(p,ec)?0:-4; break; } bool ex=fs::is_regular_file(p,ec); if(!ex&&!(m&0x200)){ r=-4; break; } int k=0; while(k<16&&mcf[k]) k++; if(k==16){ r=-7; break; } mcf[k]=_wfopen(p.c_str(),(!ex||(m&0x400))?L"w+b":(m&2)?L"r+b":L"rb"); r=mcf[k]?k:-5; break; }
  case 3: if(fd()){ fclose(mcf[a[0]]); mcf[a[0]]=nullptr; static int closed=0; if(wrote&&++closed>=3){ wrote=false; closed=0; void bot_saved(); bot_saved(); } } else r=-4; break;
  case 4: if(fd()){ fseek(fd(),(s32)a[4],(int)a[5]); r=(s32)ftell(fd()); } else r=-4; break;
  case 5: if(fd()){ fseek(fd(),0,SEEK_CUR); r=(s32)fread(eep(a[6]&0x1ffffff),1,a[3],fd()); memset(eep(a[7]&0x1ffffff),0,16); } else r=-4; break;
  case 6: wrote=true; if(fd()){ fseek(fd(),0,SEEK_CUR); u32 h=std::min(a[5],16u); size_t w=fwrite(in+0x20,1,h,fd()); if(a[3]) w+=fwrite(eep(a[6]&0x1ffffff),1,a[3],fd()); fflush(fd()); r=w==h+a[3]?(s32)w:-3; } else r=-4; break;
  case 0xa: if(fd()) fflush(fd()); else r=-4; break;
  case 0xc: { if(a[4]){ char* q=(char*)eep(a[4]&0x1ffffff); snprintf(q,1024,"%s",mccwd.empty()?"/":mccwd.c_str()); } if(a[0]){ r=-10; break; } std::string n=nm; if(n=="/") mccwd=""; else if(n!="."){ if(fs::is_directory(mcpath(nm),ec)) mccwd=n[0]=='/'?n:mccwd+"/"+n; else r=-4; } break; }
  case 0xd: { static std::vector<std::vector<u8>> list; static size_t pos; if(a[0]){ r=-10; break; } if(!(a[2]&~0u)){ list.clear(); pos=0; std::string s=nm; size_t k=s.rfind('/'); std::string dir=k==s.npos?"":s.substr(0,k+1),pat=k==s.npos?s:s.substr(k+1); auto p=mcpath(dir.empty()?"":dir.c_str()); auto add=[&](std::string n,bool isdir,u64 sz,fs::file_time_type t){ if(!wild(pat.c_str(),n.c_str())) return; std::vector<u8> e(64); mctime(&e[0],t); mctime(&e[8],t); *(u32*)&e[16]=(u32)sz; *(u16*)&e[20]=isdir?0x8427:0x8497; memcpy(&e[32],n.c_str(),std::min<size_t>(n.size(),31)); list.push_back(e); };
        if(!fs::is_directory(p,ec)){ r=-4; break; } if(p!=fs::path(g_savedir)){ add(".",true,0,fs::last_write_time(p,ec)); add("..",true,0,fs::last_write_time(p,ec)); } for(auto& e:fs::directory_iterator(p,ec)) add(e.path().filename().string(),e.is_directory(),e.is_directory()?0:e.file_size(),e.last_write_time()); }
      s32 mx=(s32)a[3]; u8* q=eep(a[4]&0x1ffffff); while(pos<list.size()&&(mx<0||r<mx)){ if(mx>=0) memcpy(q+r*64,list[pos].data(),64); pos++; r++; } break; }
  case 0xe: break;                                      // timestamps and attributes: the host file system keeps its own
  case 0xf: { auto p=mcpath(nm); if(!fs::exists(p,ec)) r=-4; else if(fs::is_directory(p,ec)&&!fs::is_empty(p,ec)) r=-6; else r=fs::remove(p,ec)?0:-5; break; }
  case 0x10: r=a[1]?-10:0; break;                       // already formatted
  case 0x12: r=a[0]?-10:7800; break;
  case 0x14: case 0x15: break;
  default: fatal("memory card service call %x",f); } return EE_HZ/500; }

// ---- service table
static const u32* W(const u8* p){ return (const u32*)p; }
void sif_init(){ ev_fn[EV_SIF]=on_jobs;
  // File service: the call itself only acknowledges; the result follows as command 0x80000011 after a result block is written to EE memory.
  rpc_native(0x80000001,[](u32 f,const u8* in,u32,u8* o,u32)->s64{ static u32 blk; struct Fd{ bool used; std::vector<u8> mem; u32 lsn,size,pos; }; static Fd fd[16]; const u32* a=(const u32*)in; s32 r=-1;
    if(f==0xff){ blk=a[0]&0x1ffffff; memcpy(o,"2420",4); return 5000; } auto FP=[&]()->Fd*{ return a[3]<16&&fd[a[3]].used?&fd[a[3]]:nullptr; }; s64 cost=20000;
    switch(f){ case 0: { std::string n=(const char*)in+0x14; int k=0; while(k<16&&fd[k].used) k++; if(k==16) break; Fd q{true,{},0,0,0}; if(n=="rom0:ROMVER"){ const char* v="0160AC20011004\n"; q.mem.assign(v,v+15); q.size=15; r=k; } else if(n.rfind("cdrom0:",0)==0&&disc_find(n,q.lsn,q.size)) r=k; else r=-2; VLOG(1,"open %s -> %d\n",n.c_str(),r); if(r>=0) fd[k]=q; break; }
      case 1: if(Fd* q=FP()){ q->mem.clear(); q->used=false; r=0; } else r=-9; break;
      case 2: { Fd* q=FP(); if(!q){ r=-9; break; } u32 n=std::min(a[5],q->size-q->pos); u8* d=eep(a[4]&0x1ffffff); if(!q->mem.empty()) memcpy(d,q->mem.data()+q->pos,n); else if(n){ u32 s0=q->pos/2048,s1=(q->pos+n+2047)/2048; std::vector<u8> t((size_t)(s1-s0)*2048); disc_read(q->lsn+s0,s1-s0,t.data()); memcpy(d,t.data()+q->pos%2048,n); cost=cd_time(s1-s0); } q->pos+=n; r=(s32)n; break; }
      case 4: { Fd* q=FP(); if(!q){ r=-9; break; } s64 b=a[5]==0?0:a[5]==1?q->pos:q->size; q->pos=(u32)std::clamp<s64>(b+(s32)a[4],0,q->size); r=(s32)q->pos; break; }
      default: fatal("file service call %x ('%.64s') is not implemented",f,(const char*)in+0x14); }
    u32 id=a[0],dst=a[1],sz=a[2]; sif_after(cost+3000,[=]{ u32* e=(u32*)eep(blk); memset(e,0,0xa4); e[0]=id; e[1]=f; e[2]=dst; e[3]=sz; e[4]=(u32)r; u32 p[8]={}; sif_send_cmd(0x80000011,p,32); }); *(u32*)o=1; return 3000; });
  rpc_native(0x80000003,[](u32 f,const u8* in,u32,u8* o,u32)->s64{ u32 iop_heap_alloc(u32); bool iop_heap_free(u32); u32 a=*(const u32*)in; switch(f){
    case 0xff: memcpy(o,"2420",4); break;
    case 1: *(u32*)o=iop_heap_alloc(a); VLOG(1,"IOP memory: %x bytes at %x\n",a,*(u32*)o); break;
    case 2: *(s32*)o=iop_heap_free(a)?0:-1; VLOG(1,"IOP memory: free %x -> %d\n",a,*(s32*)o); break;
    default: fatal("IOP memory service call %x",f); } return 5000; });
  rpc_native(0x80000006,[](u32 f,const u8* in,u32,u8* o,u32)->s64{ if(f==0xff){ memcpy(o,"2420",4); return 5000; } if(f!=0) fatal("module loader call %x",f); std::string n=(const char*)in+8; logmsg("[IOP] load %s\n",n.c_str()); static int id=20; W(in); ((s32*)o)[0]=iop_load_module(n)?id++:-203; ((s32*)o)[1]=0; return EE_HZ/100; });
  rpc_native(0x80000100,pad_rpc); rpc_native(0x80000101,pad_rpc); rpc_native(0x80000400,mc_rpc);
  rpc_native(0x80000592,[](u32,const u8*,u32,u8* o,u32)->s64{ u32 r[4]={1,0x242,0x242,0xff}; memcpy(o,r,16); return 20000; });
  rpc_native(0x8000059a,[](u32,const u8*,u32,u8* o,u32)->s64{ *(u32*)o=2; return 10000; });
  rpc_native(0x80000593,[](u32 f,const u8*,u32,u8* o,u32 on)->s64{ memset(o,0,on); if(f==4){ *(u32*)o=0; return 10000; } if(f==0x22||f==3){ *(u32*)o=f==3?0x14:1; return 10000; }
    if(f==1){ SYSTEMTIME s; GetLocalTime(&s); auto b=[](int v){ return (u8)(v/10*16+v%10); }; *(u32*)o=1; o[4]=0; o[5]=b(s.wSecond); o[6]=b(s.wMinute); o[7]=b(s.wHour); o[8]=0; o[9]=b(s.wDay); o[10]=b(s.wMonth); o[11]=b(s.wYear%100); return 10000; } fatal("disc S-command %x",f); });
  rpc_native(0x80000597,[](u32,const u8* in,u32,u8* o,u32)->s64{ const char* n=(const char*)in+0x24; u32 l,s; u32 dst=*(u32*)(in+0x124)&0x1ffffff; bool ok=disc_find(n,l,s); VLOG(1,"disc search %s -> %s\n",n,ok?"found":"missing"); if(ok){ u32* d=(u32*)eep(dst); d[0]=l; d[1]=s; } *(u32*)o=ok; return EE_HZ/2000; });
  rpc_native(0x80000595,[](u32 f,const u8* in,u32,u8* o,u32 on)->s64{ const u32* a=W(in); if(on) memset(o,0,on); switch(f){ case 0xe: *(u32*)o=2; return 5000;
      case 1: { VLOG(1,"disc read lsn %u n %u -> %08x\n",a[0],a[1],a[2]); u32 lsn=a[0],n=a[1],dst=a[2]&0x1ffffff,fin=a[5]&0x1ffffff,un=a[4]&0x1ffffff; if(dst+(u64)n*2048>0x2000000) fatal("disc read outside memory"); disc_read(lsn,n,eep(dst)); memset(eep(un),0,16); *(u32*)eep(fin)=n; return cd_time(n); }
      case 9: *(s32*)o=dstream.call(a[0],a[1],a[2],a[3]); return 20000;
      case 5: case 6: case 7: case 8: return EE_HZ/1000; default: fatal("disc N-command %x (%x %x %x %x)",f,a[0],a[1],a[2],a[3]); } }); }
