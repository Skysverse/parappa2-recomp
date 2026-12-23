#pragma once
#include "ee_core.h"
#include <string>
#include <vector>
#include <array>
// A native service answers one RPC call and returns how long it takes, in EE cycles.
typedef std::function<s64(u32 fno,const u8* in,u32 insz,u8* out,u32 outsz)> RpcFn;
void rpc_native(u32 sid,RpcFn fn);
void rpc_iop(u32 sid,u32 sd,u32 buf,std::function<void(u32 fno,u32 size,u32 rec)> dispatch);   // served by recompiled IOP code
void rpc_iop_reply(u32 rec,u32 iop_src);                                                         // finish a call taken by `dispatch`
void sif_after(s64 delay,std::function<void()> f);                                                // run on the shared event clock
void sif_send_cmd(u32 cid,const void* pkt,u32 size);
// ---- disc image
bool disc_open(const std::string& iso); bool disc_find(std::string name,u32& lsn,u32& size); void disc_read(u32 lsn,u32 n,void* dst); std::vector<u8> disc_file(const std::string& name);
extern std::string g_savedir;
bool iop_load_module(const std::string& path); void iop_reset();
struct PadState { u16 buttons; u8 rx,ry,lx,ly; bool connected; u8 press[12]; }; void pad_poll(int port,PadState& s); void pad_rumble(int port,u8 small_motor,u8 big_motor);   // buttons: 1 = pressed
void pad_vblank();
