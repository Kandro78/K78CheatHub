// State SeTarget.exe exports as `se_target` and SeTarget.Module reads through GetProcAddress on the exe.
#pragma once
#include <windows.h>

struct SeShared
{
    volatile LONG state;   // fake game state: 0 Running, 1 Loading (stdin "state Running|Loading")
    volatile LONG frames;  // Frame() calls
    volatile LONG runs;    // fake.toggle runs
    volatile LONG offs;    // fake.toggle offs
    volatile DWORD rowTid; // thread of the last row call
};

// Registers the asm Frame saw at entry (probe_x64.asm / probe_x86.asm); CallFrame loads known values into them first.
// The offsets are used by the asm: keep the layout.
#pragma pack(push, 1)
struct RegProbe
{
#ifdef _WIN64
    unsigned long long r10, r11;   // 0, 8
    unsigned long long x4, x5;     // 16, 24: low qwords of xmm4, xmm5
    unsigned long long y4hi[2];    // 32: upper half of ymm4 (with AVX)
#else
    unsigned long long x0, x7;     // 0, 8: low qwords of xmm0, xmm7
    unsigned long long y7hi[2];    // 16: upper half of ymm7 (with AVX)
#endif
    unsigned char cf;              // 48 (x64) / 32 (x86): carry flag (CallFrame sets it)
    unsigned char avx;             // 49 / 33: set by main when AVX is usable
};
#pragma pack(pop)
