// WASAPI output. The device clock is the master clock: audio_fill() tells the frame pacer how far ahead the game is.
#include "audio.h"
#include "config.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <atomic>
#include <algorithm>
#include <thread>
constexpr u32 RN=1<<15; static s16 ring[RN*2]; static std::atomic<u32> wpos{0},rpos{0}; static std::atomic<bool> live{false},stopf{false}; std::atomic<u32> audio_underruns{0}; static std::thread th; static std::atomic<u32> devlat{0};
void audio_push(const s16* p,int n){ u32 w=wpos.load(std::memory_order_relaxed); for(int i=0;i<n;i++){ u32 k=(w+i)&(RN-1); ring[k*2]=p[i*2]; ring[k*2+1]=p[i*2+1]; } wpos.store(w+n,std::memory_order_release); }
int audio_fill(){ return (int)(wpos.load()-rpos.load()); } bool audio_live(){ return live; } int audio_device_latency(){ return (int)devlat.load(); }
template<class T> struct Com{ T* p=nullptr; ~Com(){ if(p) p->Release(); } T** operator&(){ return &p; } T* operator->(){ return p; } };
static bool session(){ Com<IMMDeviceEnumerator> en; if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&en))) return false; Com<IMMDevice> dev; if(FAILED(en->GetDefaultAudioEndpoint(eRender,eConsole,&dev))) return false; Com<IAudioClient> ac; if(FAILED(dev->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)&ac))) return false;
  WAVEFORMATEX f{WAVE_FORMAT_PCM,2,48000,48000*4,4,16,0}; if(FAILED(ac->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_EVENTCALLBACK|AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,0,0,&f,nullptr))) return false; HANDLE ev=CreateEventW(nullptr,FALSE,FALSE,nullptr); ac->SetEventHandle(ev); UINT32 bn; ac->GetBufferSize(&bn); REFERENCE_TIME per=0; ac->GetDevicePeriod(&per,nullptr); devlat=(u32)(per*48/10000); Com<IAudioRenderClient> rc; if(FAILED(ac->GetService(__uuidof(IAudioRenderClient),(void**)&rc))){ CloseHandle(ev); return false; }
  DWORD ti=0; HANDLE mm=AvSetMmThreadCharacteristicsW(L"Pro Audio",&ti); bool primed=false; ac->Start(); live=true; bool ok=true; u32 want=devlat;                      // keep about one device period queued in WASAPI
  while(!stopf){ if(WaitForSingleObject(ev,200)!=WAIT_OBJECT_0){ ok=false; break; } UINT32 pad; if(FAILED(ac->GetCurrentPadding(&pad))){ ok=false; break; } u32 q=std::max<u32>(want*2,480); u32 n=pad<q?std::min(q-pad,bn-pad):0; if(!n) continue; BYTE* d; if(FAILED(rc->GetBuffer(n,&d))){ ok=false; break; }
    s16* o=(s16*)d; u32 av=(u32)audio_fill(); if(!primed&&av<(u32)cfg.audio_ms*48){ memset(o,0,n*4); } else { primed=true; u32 r=rpos.load(std::memory_order_relaxed),k=std::min(av,n); int vol=cfg.volume*256/100; for(u32 i=0;i<k;i++){ u32 j=(r+i)&(RN-1); o[i*2]=(s16)(ring[j*2]*vol>>8); o[i*2+1]=(s16)(ring[j*2+1]*vol>>8); } if(k<n){ memset(o+k*2,0,(n-k)*4); audio_underruns++; } rpos.store(r+k,std::memory_order_release); } rc->ReleaseBuffer(n,0); }
  live=false; ac->Stop(); if(mm) AvRevertMmThreadCharacteristics(mm); CloseHandle(ev); return ok; }
static void run(){ CoInitializeEx(nullptr,COINIT_MULTITHREADED); while(!stopf){ if(!session()&&!stopf) Sleep(500); } CoUninitialize(); }   // reconnects when the default device changes or disappears
void audio_start(){ th=std::thread(run); } void audio_stop(){ stopf=true; if(th.joinable()) th.join(); }
void audio_drop(int keep){ int f=audio_fill(); if(f>keep) rpos+=f-keep; }
