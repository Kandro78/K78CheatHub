// se::Start and the frame detour. The detour is a small machine-code thunk: it saves every volatile register, the
// flags and the x87/SSE/AVX state, calls Tick (the host's frame), restores them and jumps to MinHook's trampoline, so
// it fits any frame function signature and calling convention, also callers that rely on the callee's real clobber set. Only the first thread that runs the frame function serves; others pass straight through.
#include <windows.h>
#include <MinHook.h>
#include <intrin.h>
#include <immintrin.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <mutex>
#include "host.h"

bool PipeStart(const std::string& name);

void Log(const std::string& line) { se::Log(line); } // the LuaBridge pipe's log

namespace se
{
    void ServeFrame(Game (*make)());

    void Log(const std::string& line)
    {
        static std::mutex lock;
        static const std::wstring path = [] {
            HMODULE self = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ServeFrame, &self);
            wchar_t buf[MAX_PATH];
            GetModuleFileNameW(self, buf, MAX_PATH);
            std::wstring p(buf);
            size_t dot = p.find_last_of(L'.');
            return (dot != std::wstring::npos && dot > p.find_last_of(L"\\/") ? p.substr(0, dot) : p) + L".log";
        }();
        std::lock_guard<std::mutex> g(lock);
        std::ofstream f(path, std::ios::app | std::ios::binary);
        SYSTEMTIME t; GetLocalTime(&t);
        char ts[32];
        sprintf_s(ts, "%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        f << ts << line << "\r\n";
    }

    static Game (*g_make)();
    static volatile LONG g_thread; // the serving thread's id (0: none yet)
    static bool g_busy;            // only the serving thread reads or writes it
    static LONG g_faults;

    static void LogFault(DWORD code)
    {
        char b[16]; sprintf_s(b, "0x%08X", code);
        if (++g_faults <= 3) Log(std::string("frame fault ") + b + " outside a row call");
    }

    // No C++ objects here (C2712): row faults are caught inside ServeFrame; this catches the host's own.
    static void Serve()
    {
        __try { ServeFrame(g_make); }
        __except (EXCEPTION_EXECUTE_HANDLER) { LogFault(GetExceptionCode()); }
    }

    static void __cdecl Tick()
    {
        DWORD me = GetCurrentThreadId();
        InterlockedCompareExchange(&g_thread, (LONG)me, 0);
        if ((DWORD)g_thread != me || g_busy) return; // another thread, or the frame function called from our own frame
        g_busy = true;
        Serve();
        g_busy = false;
    }

    // The vector/FPU state Tick may change. Not only what the compiler emits for SeHost (/arch default: SSE2): the
    // static CRT's string and memory functions pick AVX2 code at run time and end it with vzeroupper, which clears
    // the upper halves of every ymm register (dumpbin /disasm of SeTarget.Module.dll, 2026-11-18: 172 ymm lines and
    // 18 vzeroupper on x64, 70 and 14 on x86). So the thunk saves the whole user state with XSAVE: x87, SSE (all xmm,
    // MXCSR), AVX (upper ymm) and AVX-512 (opmask, upper zmm, zmm16-31) as far as the OS enables them (XCR0); FXSAVE
    // (x87 + SSE) on a CPU or OS without XSAVE.
    struct SaveArea { bool xsave; unsigned lo, hi, size; };
    static SaveArea Area()
    {
        int c[4];
        __cpuid(c, 1);
        if (!((c[2] >> 27) & 1)) return { false, 0, 0, 512 }; // OSXSAVE
        unsigned long long mask = _xgetbv(0) & 0xE7;           // bits 0-2, 5-7; not AMX or supervisor state
        unsigned size = 576;                                   // legacy area + header
        for (int i = 2; i < 8; i++)
            if ((mask >> i) & 1) { __cpuidex(c, 0xD, i); size = (std::max)(size, (unsigned)(c[1] + c[0])); } // offset + size
        return { true, (unsigned)mask, (unsigned)(mask >> 32), size };
    }

    // Two pages: the thunk's code (made read-execute here, as MinHook checks the detour) and the slot that gets the
    // trampoline (the original) from MH_CreateHook, before the hook is enabled.
    // The thunk is transparent: every volatile general register, the flags and the XSAVE state above are as the
    // caller left them when the original starts. Stack use below the caller: the pushes plus 64 + the save area
    // rounded to 64 bytes (up to about 2.8 KB with AVX-512).
    static unsigned char* BuildThunk(void**& slot)
    {
        auto mem = (unsigned char*)VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!mem) return nullptr;
        slot = (void**)(mem + 4096);
        unsigned char* p = mem;
        auto put = [&](std::initializer_list<unsigned char> b) { for (auto c : b) *p++ = c; };
        auto put32 = [&](uint32_t v) { memcpy(p, &v, 4); p += 4; };
        SaveArea a = Area();
        uint32_t frame = 0x40 + ((a.size + 63) & ~63u); // [sp+0..3F]: x64 shadow space; [sp+40h]: the 64-aligned save area
        // XRSTOR faults unless header bytes 8-63 are zero, and XSAVE leaves them as they are: zero the header first.
        auto zeroHeader = [&](bool x64) {
            put({ 0x31, 0xC0 });                                                      // xor eax, eax
            for (uint32_t off = 0x40 + 512; off < 0x40 + 576; off += x64 ? 8 : 4)
            {
                if (x64) put({ 0x48 });
                put({ 0x89, 0x84, 0x24 }); put32(off);                                // mov [sp+off], (r/e)ax
            }
        };
        auto mask = [&] { put({ 0xB8 }); put32(a.lo); put({ 0xBA }); put32(a.hi); }; // mov eax, lo; mov edx, hi
#ifdef _WIN64
        put({ 0x9C, 0x50, 0x51, 0x52 });                       // pushfq; push rax; push rcx; push rdx
        put({ 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53 }); // push r8; push r9; push r10; push r11
        put({ 0x55, 0x48, 0x89, 0xE5 });                       // push rbp; mov rbp, rsp
        put({ 0x48, 0x81, 0xEC }); put32(frame);               // sub rsp, frame
        put({ 0x48, 0x83, 0xE4, 0xC0 });                       // and rsp, -64 (16-aligned at the call)
        if (a.xsave) { zeroHeader(true); mask(); put({ 0x48, 0x0F, 0xAE, 0x64, 0x24, 0x40 }); } // xsave64 [rsp+40h]
        else put({ 0x48, 0x0F, 0xAE, 0x44, 0x24, 0x40 });      // fxsave64 [rsp+40h]
        put({ 0x48, 0xB8 });                                   // mov rax, Tick
        void* tick = (void*)&Tick; memcpy(p, &tick, 8); p += 8;
        put({ 0xFF, 0xD0 });                                   // call rax
        if (a.xsave) { mask(); put({ 0x48, 0x0F, 0xAE, 0x6C, 0x24, 0x40 }); } // xrstor64 [rsp+40h]
        else put({ 0x48, 0x0F, 0xAE, 0x4C, 0x24, 0x40 });      // fxrstor64 [rsp+40h]
        put({ 0x48, 0x89, 0xEC, 0x5D });                       // mov rsp, rbp; pop rbp
        put({ 0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58 }); // pop r11; pop r10; pop r9; pop r8
        put({ 0x5A, 0x59, 0x58, 0x9D });                       // pop rdx; pop rcx; pop rax; popfq
        put({ 0xFF, 0x25 });                                   // jmp [rip+disp32] -> slot
        int32_t disp = (int32_t)((unsigned char*)slot - (p + 4)); put32((uint32_t)disp);
#else
        // pushad keeps every general register (ecx/edx of thiscall and fastcall); stack arguments are untouched.
        put({ 0x9C, 0x60, 0x89, 0xE5 });                       // pushfd; pushad; mov ebp, esp
        put({ 0x81, 0xEC }); put32(frame);                     // sub esp, frame
        put({ 0x83, 0xE4, 0xC0 });                             // and esp, -64
        if (a.xsave) { zeroHeader(false); mask(); put({ 0x0F, 0xAE, 0x64, 0x24, 0x40 }); } // xsave [esp+40h]
        else put({ 0x0F, 0xAE, 0x44, 0x24, 0x40 });            // fxsave [esp+40h]
        put({ 0xB8 });                                         // mov eax, Tick
        void* tick = (void*)&Tick; memcpy(p, &tick, 4); p += 4;
        put({ 0xFF, 0xD0 });                                   // call eax
        if (a.xsave) { mask(); put({ 0x0F, 0xAE, 0x6C, 0x24, 0x40 }); } // xrstor [esp+40h]
        else put({ 0x0F, 0xAE, 0x4C, 0x24, 0x40 });            // fxrstor [esp+40h]
        put({ 0x89, 0xEC, 0x61, 0x9D });                       // mov esp, ebp; popad; popfd
        put({ 0xFF, 0x25 });                                   // jmp [slot]
        memcpy(p, &slot, 4); p += 4;
#endif
        DWORD old;
        if (!VirtualProtect(mem, 4096, PAGE_EXECUTE_READ, &old)) { VirtualFree(mem, 0, MEM_RELEASE); return nullptr; }
        FlushInstructionCache(GetCurrentProcess(), mem, 4096);
        return mem;
    }

    static volatile LONG g_started;
    static bool g_pipeUp;

    static int Init(const char* pipeName, Game (*make)(), void* (*resolveFrame)(), const Refuse& checks)
    {
        std::wstring ver = ExeVersion();
        auto narrow = [](const std::wstring& w) { std::string s; for (wchar_t c : w) s += c < 128 ? (char)c : '?'; return s; };
        if (!VersionAllowed(ver, checks)) { Log("refused: exe version " + (ver.empty() ? std::string("(none)") : narrow(ver)) + " is not supported"); return 2; }
        if (auto m = BlockedModuleLoaded(LoadedModules(), checks)) { Log("refused: " + narrow(*m) + " is loaded"); return 2; }

        void* fn = resolveFrame();
        if (!fn) { Log("frame function not found"); return 2; }
        // The pipe thread runs for the process's life, so it is started once; a failed hook below can be retried.
        if (!g_pipeUp && !(g_pipeUp = PipeStart(pipeName))) { Log("pipe thread failed"); return 2; }

        g_make = make;
        void** slot = nullptr;
        unsigned char* thunk = BuildThunk(slot);
        if (!thunk) { Log("thunk alloc failed"); return 2; }
        MH_STATUS st = MH_Initialize();
        if (st == MH_OK || st == MH_ERROR_ALREADY_INITIALIZED) st = MH_CreateHook(fn, thunk, slot);
        if (st == MH_OK) st = MH_EnableHook(fn);
        if (st != MH_OK)
        {
            MH_RemoveHook(fn); // never enabled, so no thread can be in the thunk
            VirtualFree(thunk, 0, MEM_RELEASE);
            Log(std::string("hook failed: ") + MH_StatusToString(st));
            return 2;
        }
        char addr[32]; sprintf_s(addr, "%p", fn);
        SaveArea sa = Area();
        char save[64]; sprintf_s(save, sa.xsave ? "xsave mask 0x%X, %u bytes" : "fxsave, %u bytes", sa.xsave ? sa.lo : sa.size, sa.size);
        Log("hooked frame function at " + std::string(addr) + ", exe " + narrow(ver) + ", pipe " + pipeName + ", " + save);
        return 0;
    }

    bool Detour(void* target, void* detour, void** original)
    {
        MH_STATUS st = MH_Initialize();
        if (st == MH_OK || st == MH_ERROR_ALREADY_INITIALIZED) st = MH_CreateHook(target, detour, original);
        if (st == MH_OK) st = MH_EnableHook(target);
        if (st == MH_OK) return true;
        MH_RemoveHook(target);
        char addr[32]; sprintf_s(addr, "%p", target);
        Log(std::string("detour at ") + addr + " failed: " + MH_StatusToString(st));
        return false;
    }

    int Start(const char* pipeName, Game (*make)(), void* (*resolveFrame)(), Refuse checks)
    {
        if (InterlockedExchange(&g_started, 1)) { Log("already running"); return 1; }
        int r = Init(pipeName, make, resolveFrame, checks);
        if (r) InterlockedExchange(&g_started, 0); // a refused or failed start can be retried
        return r;
    }
}
