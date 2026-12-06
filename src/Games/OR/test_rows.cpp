// OR.Module.Test.dll only (never packaged): row table, hello JSON, name decoder and console-read parser for ORTests.
#include "host.h"
#include <cstring>

se::Game ORMake();
std::string ORDecodeName(const unsigned char* entry);
std::string ORTestParseNumber(const std::string& consoleOut);

static int Out(const std::string& out, char* buf, int n)
{
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}

extern "C" __declspec(dllexport) int __cdecl se_test_rows(char* buf, int n)
{
    std::string out;
    for (auto& r : ORMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\t" + r.argsHint + "\n";
    return Out(out, buf, n);
}

extern "C" __declspec(dllexport) int __cdecl se_test_cheats(char* buf, int n) { return Out(se::CheatsJson(ORMake()), buf, n); }
extern "C" __declspec(dllexport) int __cdecl or_test_name(const unsigned char* entry, char* buf, int n) { return Out(ORDecodeName(entry), buf, n); }
extern "C" __declspec(dllexport) int __cdecl or_test_parse_num(const char* s, char* buf, int n) { return Out(ORTestParseNumber(s ? s : ""), buf, n); }
