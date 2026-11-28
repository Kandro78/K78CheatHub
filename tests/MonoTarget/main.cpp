// Stand-in for a Unity Mono game: MonoTarget.exe <path to mono-2.0-bdwgc.dll> <managed dir>
// starts that Mono runtime on the game's managed DLLs, prints "ready" and sleeps until killed.
#include <windows.h>
#include <cstdio>
#include <string>

typedef void (*SetAssembliesPath)(const char*);
typedef void* (*JitInitVersion)(const char*, const char*);

static std::string Utf8(const wchar_t* w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    s.pop_back();
    return s;
}

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) { printf("usage: MonoTarget <mono dll> <managed dir>\n"); return 1; }
    HMODULE mono = LoadLibraryExW(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!mono) { printf("LoadLibrary failed %lu\n", GetLastError()); return 1; }
    auto setPath = (SetAssembliesPath)GetProcAddress(mono, "mono_set_assemblies_path");
    auto init = (JitInitVersion)GetProcAddress(mono, "mono_jit_init_version");
    if (!setPath || !init) { printf("missing export\n"); return 1; }
    setPath(Utf8(argv[2]).c_str());
    if (!init("t", "v4.0.30319")) { printf("mono_jit_init_version failed\n"); return 1; }
    printf("ready\n");
    fflush(stdout);
    Sleep(INFINITE);
}
