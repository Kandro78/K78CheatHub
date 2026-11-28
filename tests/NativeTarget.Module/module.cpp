// Test module for the bootstrap's native route: int Start(const char*) writes "started <arg>" to native.log next to this DLL.
#include <windows.h>
#include <fstream>
#include <string>

static volatile LONG g_started;

extern "C" __declspec(dllexport) int __cdecl Start(const char* arg)
{
    if (InterlockedExchange(&g_started, 1)) return 1;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&Start, &self);
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(self, buf, MAX_PATH);
    std::wstring p(buf);
    std::ofstream(p.substr(0, p.find_last_of(L"\\/") + 1) + L"native.log", std::ios::app) << "started " << arg << "\n";
    return 0;
}
