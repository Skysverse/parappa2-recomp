// Crash reporting: turns access violations and similar faults into a log entry with host and guest locations.
#include "ee_core.h"
#include <windows.h>
#include <string>
static LONG WINAPI on_fault(EXCEPTION_POINTERS* e){
  DWORD k=e->ExceptionRecord->ExceptionCode; if(k!=EXCEPTION_ACCESS_VIOLATION&&k!=EXCEPTION_STACK_OVERFLOW&&k!=EXCEPTION_ILLEGAL_INSTRUCTION&&k!=EXCEPTION_INT_DIVIDE_BY_ZERO&&k!=EXCEPTION_DATATYPE_MISALIGNMENT) return EXCEPTION_CONTINUE_SEARCH;
  static bool once=false; if(once) return EXCEPTION_CONTINUE_SEARCH; once=true;
  u64 base=(u64)GetModuleHandleW(nullptr); u64 ad=k==EXCEPTION_ACCESS_VIOLATION?e->ExceptionRecord->ExceptionInformation[1]:0; const char* w=(ad>=EE_BASE&&ad<EE_BASE+0x100000000ull)?"guest":"host";
  logmsg("CRASH %08lx at +%llx, %s %s address %llx, field %llu\n",k,(u64)e->ContextRecord->Rip-base,k==EXCEPTION_ACCESS_VIOLATION&&e->ExceptionRecord->ExceptionInformation[0]?"writing":"reading",w,w[0]=='g'?ad-EE_BASE:ad,g_field);
  if(g_cur) logmsg("guest ra %08x sp %08x a0 %08x a1 %08x v0 %08x\n",g_cur->r[31].w[0],g_cur->r[29].w[0],g_cur->r[4].w[0],g_cur->r[5].w[0],g_cur->r[2].w[0]);
  std::string s="stack:"; u64* sp=(u64*)e->ContextRecord->Rsp; char b[32]; int n=0; for(int i=0;i<400&&n<14;i++){ if(IsBadReadPtr(sp+i,8)) break; u64 v=sp[i]-base; if(v>0x1000&&v<0x4000000){ snprintf(b,32," +%llx",v); s+=b; n++; } } logmsg("%s\n",s.c_str());
  if(!GetEnvironmentVariableA("PR2_HEADLESS",nullptr,0)) MessageBoxA(nullptr,"The game hit an internal error and has to close.\nDetails were written to parappa2.log.","PaRappa the Rapper 2",MB_ICONERROR);
  TerminateProcess(GetCurrentProcess(),4); return EXCEPTION_CONTINUE_SEARCH; }
void crash_init(){ AddVectoredExceptionHandler(1,on_fault); }

// Test aid: PR2_SAMPLE=first-last samples the game thread's position every millisecond in that field range (samples.txt, see tools/hot.py).
#include <thread>
#include <vector>
#include <timeapi.h>
void sampler_start(const char* file){ const char* e=getenv("PR2_SAMPLE"); if(!e) return; unsigned long long a=0,b=0; sscanf(e,"%llu-%llu",&a,&b); HANDLE t; DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&t,0,FALSE,DUPLICATE_SAME_ACCESS); std::string file_=file; std::thread([=]{ const char* file=file_.c_str(); timeBeginPeriod(1); std::vector<u32> v; v.reserve(200000); u64 base=(u64)GetModuleHandleW(nullptr); while(g_field<a) Sleep(5); while(g_field<b){ Sleep(1); CONTEXT c{}; c.ContextFlags=CONTEXT_CONTROL; SuspendThread(t); if(GetThreadContext(t,&c)) v.push_back((u32)(c.Rip-base)); ResumeThread(t); } FILE* f=fopen(file,"w"); for(u32 x:v) fprintf(f,"%x\n",x); fclose(f); }).detach(); }
