// Test builds only (HUB_PROBE: build.cmd probe makes <X>.Module.Probe.dll, never packaged). Outside a save, once,
// about 20 s after its first frame there, the line in probe-load.txt beside the module (e.g. load "<save name>") goes
// to the game's console, so an in-game pass (testing\hub-pass.ps1) needs no input in the main menu.
#pragma once
#include <windows.h>
#include <fstream>
#include <string>

inline void ProbeLoad(const std::string& state, bool (*console)(const char*))
{
    static DWORD first = 0; // GetTickCount: the FO3 build targets a Windows without GetTickCount64
    static bool done = false;
    if (done || state == "Running") return;
    if (!first) first = GetTickCount() | 1;
    if (GetTickCount() - first < 20000) return;
    done = true;
    char path[MAX_PATH]{};
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&ProbeLoad, &self);
    GetModuleFileNameA(self, path, MAX_PATH);
    std::string file(path);
    file = file.substr(0, file.find_last_of("\\/") + 1) + "probe-load.txt";
    std::ifstream in(file);
    std::string line;
    std::getline(in, line);
    se::Log(line.empty() ? "probe: no line in " + file : "probe: " + line);
    if (!line.empty()) console(line.c_str());
}
