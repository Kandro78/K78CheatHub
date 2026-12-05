// Witcher3.Module.Test.dll only (never packaged): the row table for Witcher3Tests, without starting anything or
// touching a game. Writes into buf and returns the byte count (-1 if it does not fit).
#include "host.h"
#include <cstring>

se::Game W3Make();

// "id\tkind\ttab\tlabel\targs\n" per row
extern "C" __declspec(dllexport) int __cdecl se_test_rows(char* buf, int n)
{
    std::string out;
    for (auto& r : W3Make().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\t" + r.argsHint + "\n";
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}

// the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
extern "C" __declspec(dllexport) int __cdecl se_test_cheats(char* buf, int n)
{
    auto out = se::CheatsJson(W3Make());
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}
