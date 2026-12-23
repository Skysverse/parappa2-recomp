#pragma once
#include "common.h"
#include <string>
enum Btn { B_SELECT,B_L3,B_R3,B_START,B_UP,B_RIGHT,B_DOWN,B_LEFT,B_L2,B_R2,B_L1,B_R1,B_TRIANGLE,B_CIRCLE,B_CROSS,B_SQUARE,B_COUNT };   // same order as the PS2 pad bits
extern const char* btn_name[B_COUNT];
struct Config { std::string iso, saves="saves"; bool fullscreen=false, smooth=true; int width=960,height=720; int graphics=0,fps=60,aspect=0; int volume=100; int audio_ms=25; int key[2][B_COUNT]; int pad[B_COUNT]; };
extern Config cfg; void config_load(const std::string& path); void config_save(); std::string key_label(int vk); int key_parse(const std::string&); std::string pad_label(int); int pad_parse(const std::string&);
