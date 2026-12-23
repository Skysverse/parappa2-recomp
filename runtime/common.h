#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <immintrin.h>
using u8=uint8_t; using s8=int8_t; using u16=uint16_t; using s16=int16_t;
using u32=uint32_t; using s32=int32_t; using u64=uint64_t; using s64=int64_t;
#define INL static inline __attribute__((always_inline))
#define UNLIKELY(x) __builtin_expect(!!(x),0)
#define LIKELY(x) __builtin_expect(!!(x),1)
[[noreturn]] void fatal(const char* fmt,...);
void logmsg(const char* fmt,...);
extern int g_verbose;
#define VLOG(l,...) do{ if(UNLIKELY(g_verbose>=(l))) logmsg(__VA_ARGS__); }while(0)
