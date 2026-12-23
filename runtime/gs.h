#pragma once
#include "common.h"
// Finished picture for the current field, 32-bit RGBX, as the display circuit would send it out.
struct GsPicture { int w=0,h=0; int field=0; bool interlaced=false; u32 px[1024*512]; };
void gs_picture(GsPicture& out);
struct GsStats { u64 prims,pixels,uploads; }; extern GsStats gs_stats;
extern u8 gs_mem[];
void gs_picture_async(GsPicture& o,void (*ready)()); void gs_picture_wait();
