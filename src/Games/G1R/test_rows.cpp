// G1R.Module.Test.dll only (never packaged): the row table and the name decoder for G1RNativeTests, without a game.
#include "host.h"
#include <cstring>

se::Game G1RMake();
std::string G1RDecodeName(const unsigned char* entry);

static int Out(const std::string& out, char* buf, int n)
{
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}

// "id\tkind\ttab\tlabel\targs\n" per row
extern "C" __declspec(dllexport) int __cdecl se_test_rows(char* buf, int n)
{
    std::string out;
    for (auto& r : G1RMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\t" + r.argsHint + "\n";
    return Out(out, buf, n);
}

// the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
extern "C" __declspec(dllexport) int __cdecl se_test_cheats(char* buf, int n) { return Out(se::CheatsJson(G1RMake()), buf, n); }

// A name pool entry (2-byte header, then the text) decoded as the module does it.
extern "C" __declspec(dllexport) int __cdecl g1r_test_name(const unsigned char* entry, char* buf, int n) { return Out(G1RDecodeName(entry), buf, n); }

std::string G1RSpotLine(const std::string& line);
extern "C" __declspec(dllexport) int __cdecl g1r_test_spot(const char* line, char* buf, int n) { return Out(G1RSpotLine(line), buf, n); }
