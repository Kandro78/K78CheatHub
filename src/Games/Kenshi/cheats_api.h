// The C API between Kenshi.Module.dll (VS 2022, SeHost) and Kenshi.Cheats.dll (v100, the mod's cheats): plain C types
// only, no std types, exceptions or heap ownership across it. Strings in are const char*, strings out go into the
// caller's buffer (out, n); the return value says how it went. Every call runs on the game's main thread.
#pragma once
#include <stdint.h>

extern "C"
{
    typedef int (__cdecl *KcDetourFn)(void* target, void* detour, void** original); // 1 = hooked
    typedef void (__cdecl *KcLogFn)(int error, const char* line);

    // Every export catches all C++ exceptions: none crosses this boundary.
    // Fills the stub slots from base, keeps the callbacks and installs the cheats' hooks through detour.
    // Returns how many hooks failed (0 = all in), -1 when the start threw (logged).
    typedef int (__cdecl *KcInitFn)(uintptr_t base, KcDetourFn detour, KcLogFn log);
    // 1 while a game is loaded (the player has a squad), else 0.
    typedef int (__cdecl *KcLiveFn)();
    // The mod's per-frame work (its main-loop hook body), dt = the frame time the game passes. 0 done, 2 threw (logged).
    typedef int (__cdecl *KcTickFn)(float dt);
    // Toggles (1 on, 0 off) and numbers (the value): 0 done, 1 bad input (no save loaded), 2 threw (logged), -1 unknown id.
    typedef int (__cdecl *KcSetFn)(const char* id, double value);
    // A number's current value: 1 = *value set, 0 = none.
    typedef int (__cdecl *KcReadFn)(const char* id, double* value);
    // Actions and list verbs. args "name=value;...", key = the picked entry ("" if none).
    // 0 done (out: the done text), 1 bad input (out: the reason), 2 failed (out: the C++ error), -1 unknown id.
    typedef int (__cdecl *KcActFn)(const char* id, int verb, const char* args, const char* key, char* out, int n);
    // A list's entries as "key\tlabel\n" lines: the byte count, -needed when n is too small, or -1 for an unknown id.
    // -2 failed (out: the C++ error). An id with nothing to list writes nothing and returns 0.
    typedef int (__cdecl *KcEntriesFn)(const char* id, const char* key, char* out, int n);
}
