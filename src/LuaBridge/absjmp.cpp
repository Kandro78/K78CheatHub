// Fallback hook for x64 targets with no free memory within +-2 GB (TWW3, 2026-11-28: Warhammer3.exe and its
// reservations fill that whole range, so MinHook's rel32 relay cannot be placed: MH_ERROR_MEMORY_ALLOC).
// Writes a 14-byte absolute jump (FF 25 00000000 <addr64>) at the target; the trampoline (the replaced instructions
// plus a jump back) can live anywhere. Only taken when the replaced instructions are position-independent: no
// RIP-relative operand, no relative branch, no control flow; otherwise it refuses and nothing is written.
// Other threads are suspended while the bytes change; one stopped inside them is moved to the same offset in the
// trampoline (the copy is position-independent, so that is the same code).
#include <windows.h>
#include <tlhelp32.h>
#include <cstring>
#include <string>
#include <vector>
#if defined(_M_X64)
#include "hde64.h"
#endif

namespace
{
    struct Patch { unsigned char* target; unsigned char saved[32]; size_t len; unsigned char* tramp; };
    std::vector<Patch> g_patches;

    // Suspends every other thread of this process; a thread whose RIP lies in [from, from+len) moves to `to` + offset.
    // Every handle is opened (and the vector filled) BEFORE the first thread is suspended: a suspended thread may hold
    // the heap lock, so nothing may allocate once suspending starts (as MinHook's own Freeze does).
    std::vector<HANDLE> Freeze(unsigned char* from, size_t len, unsigned char* to)
    {
        std::vector<HANDLE> out;
#if defined(_M_X64)
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE) return out;
        THREADENTRY32 te{ sizeof te };
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
        {
            if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId()) continue;
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, te.th32ThreadID)) out.push_back(h);
        }
        CloseHandle(snap);
        for (HANDLE& h : out) // no allocation from here on
        {
            if (SuspendThread(h) == (DWORD)-1) { CloseHandle(h); h = nullptr; continue; }
            CONTEXT c{}; c.ContextFlags = CONTEXT_CONTROL;
            if (GetThreadContext(h, &c) && c.Rip >= (DWORD64)from && c.Rip < (DWORD64)(from + len))
            {
                c.Rip = (DWORD64)to + (c.Rip - (DWORD64)from);
                SetThreadContext(h, &c);
            }
        }
#endif
        return out;
    }

    void Unfreeze(std::vector<HANDLE>& threads)
    {
        for (HANDLE h : threads) if (h) { ResumeThread(h); CloseHandle(h); }
        threads.clear();
    }
}

// "" on success (*orig is the trampoline), else why nothing was hooked.
std::string AbsHookCreate(void* target, void* detour, void** orig)
{
#if !defined(_M_X64)
    (void)target; (void)detour; (void)orig;
    return "absolute hook is x64 only";
#else
    auto* p = static_cast<unsigned char*>(target);
    size_t len = 0;
    while (len < 14)
    {
        hde64s hs;
        unsigned n = hde64_disasm(p + len, &hs);
        if ((hs.flags & F_ERROR) || n == 0) return "cannot decode the first bytes";
        bool ripRel = (hs.flags & F_MODRM) && hs.modrm_mod == 0 && hs.modrm_rm == 5;
        bool flow = hs.opcode == 0xC3 || hs.opcode == 0xC2 || hs.opcode == 0xCC || hs.opcode == 0xE8 || hs.opcode == 0xE9
            || hs.opcode == 0xEB || (hs.opcode == 0xFF && hs.modrm_reg >= 2 && hs.modrm_reg <= 5);
        if ((hs.flags & F_RELATIVE) || ripRel || flow) return "the first bytes hold a relative or control-flow instruction";
        len += n;
    }
    if (len > sizeof Patch{}.saved) return "first instructions too long";

    auto* tramp = static_cast<unsigned char*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!tramp) return "VirtualAlloc failed (" + std::to_string(GetLastError()) + ")";
    unsigned char jmp[14] = { 0xFF, 0x25, 0, 0, 0, 0 };
    std::memcpy(tramp, p, len);
    unsigned long long back = (unsigned long long)(p + len);
    std::memcpy(jmp + 6, &back, 8);
    std::memcpy(tramp + len, jmp, 14);
    FlushInstructionCache(GetCurrentProcess(), tramp, 64);
    *orig = tramp; // set before the jump goes live

    Patch rec{ p, {}, len, tramp };
    std::memcpy(rec.saved, p, len);
    unsigned char patch[32];
    std::memset(patch, 0x90, len);
    unsigned long long to = (unsigned long long)detour;
    std::memcpy(patch, jmp, 6);
    std::memcpy(patch + 6, &to, 8);

    DWORD old = 0;
    if (!VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old)) { VirtualFree(tramp, 0, MEM_RELEASE); *orig = nullptr; return "VirtualProtect failed"; }
    auto threads = Freeze(p, len, tramp);
    std::memcpy(p, patch, len);
    Unfreeze(threads);
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    g_patches.push_back(rec);
    return "";
#endif
}

// Puts the original bytes back (the trampolines stay allocated: a thread may still be running in one).
void AbsHookRemoveAll()
{
    for (auto& r : g_patches)
    {
        DWORD old = 0;
        if (!VirtualProtect(r.target, r.len, PAGE_EXECUTE_READWRITE, &old)) continue;
        auto threads = Freeze(r.target, r.len, r.tramp);
        std::memcpy(r.target, r.saved, r.len);
        Unfreeze(threads);
        VirtualProtect(r.target, r.len, old, &old);
        FlushInstructionCache(GetCurrentProcess(), r.target, r.len);
    }
    g_patches.clear();
}
