#pragma once
#include "common.h"
#include <atomic>
void audio_start(); void audio_stop(); void audio_push(const s16* stereo,int frames); int audio_fill(); bool audio_live(); int audio_device_latency(); void audio_drop(int keep); extern std::atomic<u32> audio_underruns;
