#pragma once
#include "ee_ops.h"
#include <functional>
#include <string>
// ---- virtual time, in EE cycles (294.912 MHz). Everything the guest can observe derives from this clock.
constexpr s64 EE_BOOST=3;                              // CPU cycles per real EE cycle. Only shortens loading: game speed follows vsync and the sound clock.
constexpr s64 EE_HZ=294912000*EE_BOOST;
constexpr s64 SPU_CYC=6144*EE_BOOST;                   // EE cycles per 48 kHz sample
constexpr s64 VBL_NUM=EE_HZ*1001, VBL_DEN=60000;       // cycles per field = VBL_NUM/VBL_DEN (59.94 Hz)
constexpr int LINES=262;                               // scanlines per field used by the H-blank counters
enum Ev { EV_VBL_START, EV_VBL_END, EV_ALARM, EV_IOP, EV_SPU, EV_DMA0, EV_DMA_LAST=EV_DMA0+9, EV_SIF, EV_IPU, EV_KICK, EV_VIF1, EV_COUNT };
extern s64 ev_time[EV_COUNT];
typedef void (*EvFn)(s64 when);
extern EvFn ev_fn[EV_COUNT];
s64 now();
void ev_at(Ev,s64 t);        // absolute time
void ev_in(Ev,s64 dt);
void ev_off(Ev);
extern EE* g_cur;            // context of the running guest thread or interrupt handler
extern u64 g_field;          // fields since boot
// ---- interrupts
enum { INTC_GS=0, INTC_SBUS=1, INTC_VBON=2, INTC_VBOFF=3, INTC_VIF0=4, INTC_VIF1=5, INTC_VU0=6, INTC_VU1=7, INTC_IPU=8, INTC_T0=9 };
void intc_raise(int n); void dmac_raise(int ch);
extern u32 intc_stat, intc_mask, dmac_stat;
u32 dmac_stat_read(); void dmac_stat_write(u32);
// ---- kernel
void kernel_boot(u32 entry);
void kernel_vblank(bool start);
u32 ee_call(u32 fn,u32 a0,u32 a1=0,u32 a2=0,u32 a3=0);  // run a guest function to completion in interrupt context
void ee_table_init();
void mem_init();
void hw_init(); void sif_init(); void hw_reset_dma();
void sif_setdma(u32 list,int n); void sif0_rearm();
u32 sif_getreg(u32); void sif_setreg(u32,u32);
void dma_start(int ch);
extern u32 gs_csr_field;
[[noreturn]] void quit(int code);
void sched_yield_check();
extern u8 iop_ram[]; constexpr u32 IOP_RAM=0x200000;
void host_vsync();
std::string dump_threads();
