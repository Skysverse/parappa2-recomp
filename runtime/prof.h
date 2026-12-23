#pragma once
#include "common.h"
// Coarse time split per subsystem; PR2_PROF=1 prints averages every 300 fields.
enum { P_GS,P_VU,P_SPU,P_TEX,P_PIC,P_N }; extern u64 prof_t[P_N]; extern bool prof_on;
struct Prof { int k; u64 t; Prof(int k_):k(k_),t(prof_on?__rdtsc():0){} ~Prof(){ if(prof_on) prof_t[k]+=__rdtsc()-t; } };
void prof_field();
