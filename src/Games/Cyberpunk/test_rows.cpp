// Cyberpunk.Module.Test.dll only (never packaged): the row table and the address-file check for CyberpunkTests, without
// starting anything or touching a running game.
#include "addresses.h"
#include "host.h"
#include <windows.h>
#include <cstring>
#include <string>

se::Game CPMake();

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
    for (auto& r : CPMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\t" + r.argsHint + "\n";
    return Out(out, buf, n);
}

// Parses the address file and reads the exe's headers from disk; hashes is a comma-separated decimal list.
// Answer: "entries=<n> stamp=<match|differs> missing=<hash,...> unchecked=<hash,...> refusal=<none|text>": missing = no address
// and no stand-in (the RVAs must fall inside the exe's sections), unchecked = not among those trainer_start asks for.
extern "C" __declspec(dllexport) int __cdecl cp_test_addresses(const wchar_t* json, const wchar_t* exe, const char* hashes, char* buf, int n)
{
    cp::AddressTable t;
    std::string why = cp::ParseAddresses(json, t);
    if (!why.empty()) return Out("error=" + why, buf, n);
    unsigned char head[4096]{};
    DWORD got = 0;
    HANDLE f = CreateFileW(exe, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return Out("error=cannot open exe", buf, n);
    ReadFile(f, head, sizeof head, &got, nullptr);
    CloseHandle(f);
    std::vector<uint32_t> secs;
    uint32_t stamp = 0;
    if (!cp::PeInfo(head, got, secs, stamp)) return Out("error=exe headers", buf, n);
    std::string missing, unchecked;
    for (const char* p = hashes; *p;)
    {
        char* end = nullptr;
        uint32_t h = (uint32_t)strtoul(p, &end, 10);
        if (end == p) break;
        if (!cp::Covered(t, secs, h)) missing += (missing.empty() ? "" : ",") + std::to_string(h);
        if (!cp::Needed(h)) unchecked += (unchecked.empty() ? "" : ",") + std::to_string(h);
        p = *end == ',' ? end + 1 : end;
    }
    auto refusal = cp::CheckNeeded(t, secs);
    return Out("entries=" + std::to_string(t.entries.size()) + " stamp=" + (stamp == t.stamp ? "match" : "differs") + " missing=" + missing +
               " unchecked=" + unchecked + " refusal=" + (refusal.empty() ? "none" : refusal), buf, n);
}

// the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
extern "C" __declspec(dllexport) int __cdecl se_test_cheats(char* buf, int n)
{
    auto out = se::CheatsJson(CPMake());
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}
