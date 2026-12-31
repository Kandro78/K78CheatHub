// Sekiro.Module.Test.dll only (never packaged): the row table and the hello's Cheats for SekiroTests, without starting anything
// or touching a running game (building the rows reads no game memory).
#include "host.h"
#include <cstring>
#include <string>

se::Game SekiroMake();

namespace
{
    int Out(const std::string& s, char* buf, int n)
    {
        if ((int)s.size() >= n) return -1;
        memcpy(buf, s.data(), s.size());
        return (int)s.size();
    }
}

// "id\tkind\ttab\tlabel\targs\n" per row
extern "C" __declspec(dllexport) int __cdecl se_test_rows(char* buf, int n)
{
    std::string out;
    for (auto& r : SekiroMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\t" + r.argsHint + "\n";
    return Out(out, buf, n);
}

// The hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
extern "C" __declspec(dllexport) int __cdecl se_test_cheats(char* buf, int n)
{
    return Out(se::CheatsJson(SekiroMake()), buf, n);
}
