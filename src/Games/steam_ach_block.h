// Test builds only (SE_TEST): keeps Steam achievements and stats from being set while a smoke test runs cheats.
// Patches the game's ISteamUserStats vtable (STEAMUSERSTATS_INTERFACE_VERSION011, the version in both Souls games'
// steam_api64.dll): SetStat x2 (3, 4), SetAchievement (7), StoreStats (10). The vtable is in steamclient64.dll's
// memory of this process only; nothing changes for other processes or after the game quits.
#pragma once
#include <windows.h>
#include <string>

namespace achblock {
inline bool __fastcall No2(void*, const char*, int) { return false; }
inline bool __fastcall NoAch(void*, const char*) { return false; }
inline bool __fastcall NoStore(void*) { return true; } // "stored": the game keeps no retry loop

inline std::string Install()
{
    HMODULE api = GetModuleHandleW(L"steam_api64.dll");
    auto get = api ? (void* (*)())GetProcAddress(api, "SteamUserStats") : nullptr;
    void* stats = get ? get() : nullptr;
    if (!stats) return "achievement block: no ISteamUserStats (Steam not running?)";
    void** vt = *(void***)stats;
    DWORD old;
    if (!VirtualProtect(vt, 11 * sizeof(void*), PAGE_READWRITE, &old)) return "achievement block: VirtualProtect failed";
    vt[3] = (void*)&No2; vt[4] = (void*)&No2; vt[7] = (void*)&NoAch; vt[10] = (void*)&NoStore;
    VirtualProtect(vt, 11 * sizeof(void*), old, &old);
    return "achievement block: SetStat, SetAchievement, StoreStats patched (test build)";
}
}
