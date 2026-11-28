// Offline stand-in for a script-extender game: SeTarget.exe (x64 and Win32, file version 1.2.3.4).
// Prints "pid <n>", "main <thread id>" and "ready", then calls the exported Frame() every 10 ms on its main thread and
// prints "frame mismatch <n>" when Frame returns a wrong sum (a detour that loses an argument register) and
// "frame mismatch reg <name> <n>" when Frame got another value in a volatile register than CallFrame put there
// (a detour that is not transparent). Frame and CallFrame are in probe_<arch>.asm.
// stdin commands (reader thread): "state Running|Loading" sets the fake game state; "info" prints
// "info frames=<n> runs=<n> offs=<n> rowTid=<n> byte=<first byte of Frame, hex>"; "quit" exits.
#include <windows.h>
#include <intrin.h>
#include <cstdio>
#include <iostream>
#include <mutex>
#include <string>
#include "shared.h"

extern "C" __declspec(dllexport) SeShared se_target = {};
static std::mutex g_out;

static void Print(const std::string& s) { std::lock_guard<std::mutex> g(g_out); printf("%s\n", s.c_str()); fflush(stdout); }

extern "C" RegProbe g_probe = {};
extern "C" void SeFrame();        // exported as Frame through /EXPORT (CMakeLists)
extern "C" int __cdecl CallFrame();

// Frame's body. Integer and floating-point arguments in registers (x64: rcx, xmm1, r8, xmm3) and on the stack
// (x64 5th, all of x86).
extern "C" int __cdecl FrameBody(int a, double b, int c, double d, int e)
{
    InterlockedIncrement(&se_target.frames);
    return a + (int)b + c + (int)d + e;
}

static DWORD WINAPI Commands(LPVOID)
{
    for (std::string line; std::getline(std::cin, line);)
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "state Running") se_target.state = 0;
        else if (line == "state Loading") se_target.state = 1;
        else if (line == "quit") ExitProcess(0);
        else if (line == "info")
        {
            char buf[160];
            sprintf_s(buf, "info frames=%ld runs=%ld offs=%ld rowTid=%lu byte=%02X", se_target.frames, se_target.runs, se_target.offs,
                se_target.rowTid, *(volatile unsigned char*)&SeFrame);
            Print(buf);
        }
    }
    return 0;
}

int main()
{
    Print("pid " + std::to_string(GetCurrentProcessId()));
    Print("main " + std::to_string(GetCurrentThreadId()));
    CloseHandle(CreateThread(nullptr, 0, Commands, nullptr, 0, nullptr));
    int cpu[4];
    __cpuid(cpu, 1);
    bool osxsave = (cpu[2] >> 27) & 1, avx = (cpu[2] >> 28) & 1;
    g_probe.avx = osxsave && avx && (_xgetbv(0) & 6) == 6;
    Print(std::string("avx ") + (g_probe.avx ? "1" : "0"));
    Print("ready");
    const unsigned long long hi[2] = { 0xAAAABBBBCCCCDDDDull, 0xEEEEFFFF00001111ull };
    for (int n = 1;; n++)
    {
        RegProbe clean = {};
        clean.avx = g_probe.avx;
        g_probe = clean;
        if (CallFrame() != 15) Print("frame mismatch " + std::to_string(n));
        auto bad = [&](const char* reg) { Print(std::string("frame mismatch reg ") + reg + " " + std::to_string(n)); };
#ifdef _WIN64
        if (g_probe.r10 != 0x1111222233334444ull) bad("r10");
        if (g_probe.r11 != 0x5555666677778888ull) bad("r11");
        if (g_probe.x4 != 0x0123456789ABCDEFull) bad("xmm4");
        if (g_probe.x5 != 0x0FEDCBA987654321ull) bad("xmm5");
        if (g_probe.avx && (g_probe.y4hi[0] != hi[0] || g_probe.y4hi[1] != hi[1])) bad("ymm4-upper");
#else
        if (g_probe.x0 != 0x0123456789ABCDEFull) bad("xmm0");
        if (g_probe.x7 != 0x0FEDCBA987654321ull) bad("xmm7");
        if (g_probe.avx && (g_probe.y7hi[0] != hi[0] || g_probe.y7hi[1] != hi[1])) bad("ymm7-upper");
#endif
        if (g_probe.cf != 1) bad("cf");
        Sleep(10);
    }
}
