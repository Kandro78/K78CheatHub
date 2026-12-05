// DAO.Module.Test.dll only (never packaged): the row table for DAOTests.DAO_Rows, without starting anything or touching
// the game: "id\tkind\ttab\tlabel\n" per row. The DLL is 32-bit, so the test runs SysWOW64's rundll32 on se_test_rows_file.
#include <cstdio>
#include "host.h"

se::Game DAOMake();

#pragma comment(linker, "/EXPORT:se_test_rows_file=_se_test_rows_file@16")
extern "C" void __stdcall se_test_rows_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    std::string out;
    for (auto& r : DAOMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\n";
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}

// rundll32 entry: the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
#pragma comment(linker, "/EXPORT:se_test_cheats_file=_se_test_cheats_file@16")
extern "C" void __stdcall se_test_cheats_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    auto out = se::CheatsJson(DAOMake());
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}
