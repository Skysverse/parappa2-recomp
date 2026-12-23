#pragma once
#include "common.h"
void spu2_reset(); u16 spu2_r(u32 a); void spu2_w(u32 a,u16 v);
void spu2_dma_w32(int core,u32 reg,u32 v); u32 spu2_dma_r32(int core,u32 reg);
void spu2_run(int n,s16* out);                    // n stereo samples at 48 kHz
void iop_spu_irq(); void iop_dma_irq(int core);   // raised by the SPU, delivered to the recompiled drivers
extern u64 spu2_samples;
