// FNV.Module.Test.dll only (never packaged): the row table for FNVTests.FNV_RowsCoverMenu, without starting anything
// or touching the game: "id\tkind\ttab\tlabel\n" per row. The DLL is 32-bit, so the 64-bit test process can't load
// it: the test runs SysWOW64's rundll32 on se_test_rows_file, which writes the table to the file named on its command line.
#include <cstdio>
#include <cstring>
#include "host.h"

se::Game FNVMake();
std::string FNVPatchAchievements(unsigned char* site);

namespace
{
    std::string Table()
    {
        std::string out;
        for (auto& r : FNVMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\n";
        return out;
    }
}

// into buf, returns the byte count (-1 if it does not fit); for a same-bitness caller
extern "C" __declspec(dllexport) int __cdecl se_test_rows(char* buf, int n)
{
    auto out = Table();
    if ((int)out.size() >= n) return -1;
    std::memcpy(buf, out.data(), out.size());
    return (int)out.size();
}

// rundll32 entry (undecorated name for rundll32's lookup)
#pragma comment(linker, "/EXPORT:se_test_rows_file=_se_test_rows_file@16")
extern "C" void __stdcall se_test_rows_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    auto out = Table();
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}

// rundll32 entry: the achievement patch on read-only code pages holding each case's two bytes; one line per case:
// "<before> -> <after> prot=<restored 1/0> <result or ok>"
#pragma comment(linker, "/EXPORT:se_test_guard_file=_se_test_guard_file@16")
extern "C" void __stdcall se_test_guard_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    const unsigned char cases[][2] = { { 0x74, 0x05 }, { 0x75, 0x12 }, { 0x66, 0x90 }, { 0xE9, 0x00 }, { 0x90, 0x90 } };
    for (auto& c : cases)
    {
        auto page = static_cast<unsigned char*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        page[100] = c[0];
        page[101] = c[1];
        DWORD old = 0;
        VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old);
        auto result = FNVPatchAchievements(page + 100);
        MEMORY_BASIC_INFORMATION mbi{};
        VirtualQuery(page + 100, &mbi, sizeof mbi);
        fprintf(f, "%02X %02X -> %02X %02X prot=%d %s\n", c[0], c[1], page[100], page[101], mbi.Protect == PAGE_EXECUTE_READ, result.empty() ? "ok" : result.c_str());
        VirtualFree(page, 0, MEM_RELEASE);
    }
    fclose(f);
}

// rundll32 entry: rows.h's engine-toggle sync on stand-in state (a Sync no row set never writes): "ok" or the failed check
std::string FNVSyncSelfTest();
#pragma comment(linker, "/EXPORT:se_test_sync_file=_se_test_sync_file@16")
extern "C" void __stdcall se_test_sync_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    auto fail = FNVSyncSelfTest();
    fputs(fail.empty() ? "ok" : fail.c_str(), f);
    fclose(f);
}

// rundll32 entry: the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
#pragma comment(linker, "/EXPORT:se_test_cheats_file=_se_test_cheats_file@16")
extern "C" void __stdcall se_test_cheats_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    auto out = se::CheatsJson(FNVMake());
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}
