#pragma once
#include "ee_core.h"
u32 vif1_feed(const u32* w,u32 n);   // returns the words taken: stops at a quadword boundary once VU1 is running
 void vif1_reset(); extern u32 vif1_stat; bool vif1_stalled(); void vif1_busy_for(u32 vu_cycles);
void gif_feed(int path,const u8* qw,u32 nqw,bool* eop=nullptr); void gif_reset();
void gs_write(u32 reg,u64 v); void gs_image(const u8* p,u32 bytes); void gs_priv_w(u32 a,u64 v); u64 gs_priv_r(u32 a); void gs_readback(u8* p,u32 bytes); void gs_init(); void gs_strip(const u8* p,u32 n); bool gs_drawing();
void vu1_run(u32 pc); extern u8 vu1_mem[0x4000+64]; extern u32 vu1_top,vu1_itop; void vu1_check_program(u32 addr,const u32* w,u32 n); void vu1_xgkick(u32 addr,u32 cycle); void vu1_init();
void ipu_w32(u32 a,u32 v); u32 ipu_r32(u32 a); u64 ipu_r64(u32 a); void ipu_infifo(const u8* p,u32 nqw); void ipu_dma_try(); void ipu_out_start(); u32 ipu_in_space();
struct DmaCh { u32 chcr,madr,qwc,tadr,asr0,asr1,sadr; }; extern DmaCh dch[10]; extern u32 d_ctrl,d_pcr,d_sqwc,d_rbor,d_rbsr,d_stadr,d_enable;
void dma_done(int ch,s64 cycles); const u8* dma_ptr(u32 a);
