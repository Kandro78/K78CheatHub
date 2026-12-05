// FO3.Module.Test.dll only (never packaged): the row table for FO3Tests.FO3_RowsCoverMenu, without starting anything
// or touching the game: "id\tkind\ttab\tlabel\n" per row. The DLL is 32-bit, so the 64-bit test process can't load
// it: the test runs SysWOW64's rundll32 on se_test_rows_file, which writes the table to the file named on its command line.
#include <cstdio>
#include <cstring>
#include "host.h"
#include "Game.h"

se::Game FO3Make();

// rundll32 entry (undecorated name for rundll32's lookup)
#pragma comment(linker, "/EXPORT:se_test_rows_file=_se_test_rows_file@16")
extern "C" void __stdcall se_test_rows_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    std::string out;
    for (auto& r : FO3Make().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\n";
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}

// Game::HasNumber (Eval throws when it says no) over console texts: one "0"/"1" per sample, in FO3_EvalReadCheck's order
#pragma comment(linker, "/EXPORT:se_test_hasnumber_file=_se_test_hasnumber_file@16")
extern "C" void __stdcall se_test_hasnumber_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    static const char* const samples[] = {
        "GetItemCount >> 37.00\n", "Perk Rank >> 0\n", "GameHour = 12.00\n", "GetBaseAV >> -5.00\n",
        "", "\n", "SCRIPTS: line 1: Script command \"Foo\" not found.\n", "GetAV >> \n", "Karma\n",
    };
    for (const char* s : samples) fputc(Game::HasNumber(s) ? '1' : '0', f);
    fclose(f);
}

// rundll32 entry: rows.h's engine-toggle sync on stand-in state (a Sync no row set never writes): "ok" or the failed check
std::string FO3SyncSelfTest();
#pragma comment(linker, "/EXPORT:se_test_sync_file=_se_test_sync_file@16")
extern "C" void __stdcall se_test_sync_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    auto fail = FO3SyncSelfTest();
    fputs(fail.empty() ? "ok" : fail.c_str(), f);
    fclose(f);
}

// rundll32 entry: the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
#pragma comment(linker, "/EXPORT:se_test_cheats_file=_se_test_cheats_file@16")
extern "C" void __stdcall se_test_cheats_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    auto out = se::CheatsJson(FO3Make());
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}
