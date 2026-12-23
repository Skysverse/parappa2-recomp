#pragma once
// Shows pictures in the window: finished ones from the software renderer, or recorded fields drawn by the GPU renderer at the monitor's own rate.
#include "gs.h"
#include "gfx.h"
#include <windows.h>
void present_start(HWND w); void present_stop();                                          // stop also writes the statistics
void present_pause(bool on); bool present_paused(); GsPicture& present_slot(); void present_slot_ready(); void present_slot_due(double due);                                       // software renderer: fill the slot, then report it (may run on a drawing thread)
void present_field(GRecP rec,double due); void present_download();                       // GPU renderer: a recorded field and when it is complete; bring its buffers back to PS2 memory
struct Settings3D{ bool gpu=false,smooth=false; GQuality q; }; Settings3D present_settings();   // what the current options ask for
void present_load(double share);                                                          // share of a field's time the game itself needed: above about 0.8 the renderer holds back
double present_refresh(); double present_qpc(); void thread_boost(); u32 present_count();
