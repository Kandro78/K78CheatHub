// FO4.Module.Test.dll only (never packaged): the row table for FO4Tests.FO4_RowsCoverMenu and the byte-checked sites for
// FO4Tests.FO4_SitesMatchExe, without starting anything or touching the game. Each writes text into buf and returns the
// byte count (-1 if it does not fit).
#include "host.h"
#include <cstring>

se::Game FO4Make();
std::string FO4Sites();

namespace
{
    int Put(const std::string& out, char* buf, int n)
    {
        if ((int)out.size() >= n) return -1;
        memcpy(buf, out.data(), out.size());
        return (int)out.size();
    }
}

// "id\tkind\ttab\tlabel\n" per row
extern "C" __declspec(dllexport) int __cdecl se_test_rows(char* buf, int n)
{
    std::string out;
    for (auto& r : FO4Make().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\n";
    return Put(out, buf, n);
}

// the No Reload record rules (world gone, loads, saves) on a stand-in weapon: 0 = pass
int FO4TestRecords();
extern "C" __declspec(dllexport) int __cdecl se_test_records() { return FO4TestRecords(); }

// "rva hexbytes\n" per site ResolveFrame compares
extern "C" __declspec(dllexport) int __cdecl se_test_sites(char* buf, int n) { return Put(FO4Sites(), buf, n); }

// the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
extern "C" __declspec(dllexport) int __cdecl se_test_cheats(char* buf, int n)
{
    auto out = se::CheatsJson(FO4Make());
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}
