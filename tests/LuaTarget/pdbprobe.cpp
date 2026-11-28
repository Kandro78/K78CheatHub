// PdbProbe.exe <module file> <version 5.1|5.2|5.3> <hook>: resolves the bridge's Lua API and the hook target from the
// module's own PDB with the bridge's code (pdb.cpp, lua_api.h), on the file only (nothing loaded or run).
// Prints "missing <name>" or "ok <hook> +<offset>" and exits 0 only when everything was found.
#include <cstdio>
#include "lua_api.h"
#include "pdb.h"

int wmain(int argc, wchar_t** argv)
{
    if (argc < 4) { printf("usage: PdbProbe.exe <module> <version> <hook>\n"); return 1; }
    const DWORD64 base = 0x10000000; // any address: the file is only read
    PdbSymbols pdb;
    std::string err = pdb.Open(argv[1], base);
    if (!err.empty()) { printf("error %s\n", err.c_str()); return 1; }
    int ver = !wcscmp(argv[2], L"5.1") ? 51 : !wcscmp(argv[2], L"5.3") ? 53 : 52;
    LuaApi api;
    std::string missing = api.Resolve([&](const char* n) { return pdb.Find(n); }, ver);
    if (!missing.empty()) { printf("missing %s\n", missing.c_str()); return 1; }
    char hook[128];
    WideCharToMultiByte(CP_UTF8, 0, argv[3], -1, hook, sizeof hook, nullptr, nullptr);
    void* target = pdb.Find(hook);
    if (!target) { printf("missing %s\n", hook); return 1; }
    printf("ok %s +%llx\n", hook, (unsigned long long)((uintptr_t)target - base));
    return 0;
}
