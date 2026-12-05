// Settlers4.Module.Test.dll only (never packaged): rundll32 entries for Settlers4Tests, each writing its result to the file
// named on the command line (the DLL is 32-bit, so the 64-bit test process can't load it). Nothing here touches the game:
// the rows are built without S4ModApi, the state check runs on stand-in bytes.
#include <cstdio>
#include <string>
#include "host.h"

se::Game S4Make();
std::string S4StateFor(bool inGame, const unsigned char* stateGame);
bool S4Blocked(const wchar_t* module);

static void Write(const char* path, const std::string& text)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

// "id\tkind\ttab\tlabel\n" per row
#pragma comment(linker, "/EXPORT:se_test_rows_file=_se_test_rows_file@16")
extern "C" void __stdcall se_test_rows_file(void*, void*, const char* path, int)
{
    std::string out;
    for (auto& r : S4Make().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\n";
    Write(path, out);
}

// "id\tdesc\n" per row
#pragma comment(linker, "/EXPORT:se_test_descs_file=_se_test_descs_file@16")
extern "C" void __stdcall se_test_descs_file(void*, void*, const char* path, int)
{
    std::string out;
    for (auto& r : S4Make().rows) out += r.id + "\t" + r.desc + "\n";
    Write(path, out);
}

// the state for: a stand-in CStateGame with the +0xA4 network flag set, one with it clear, outside a map, no CStateGame
#pragma comment(linker, "/EXPORT:se_test_state_file=_se_test_state_file@16")
extern "C" void __stdcall se_test_state_file(void*, void*, const char* path, int)
{
    unsigned char mp[0x200] = {}, sp[0x200] = {};
    mp[0xA4] = 1;
    Write(path, S4StateFor(true, mp) + "|" + S4StateFor(true, sp) + "|" + S4StateFor(false, sp) + "|" + S4StateFor(true, nullptr));
}

// a faulting "tick" step: "fault|<strike player after>" ("ok|..." when it did not fault)
std::string S4StrikeAfterFailedTick();
#pragma comment(linker, "/EXPORT:se_test_strike_file=_se_test_strike_file@16")
extern "C" void __stdcall se_test_strike_file(void*, void*, const char* path, int) { Write(path, S4StrikeAfterFailedTick()); }

// the refuse list: blocked names, then allowed ones
#pragma comment(linker, "/EXPORT:se_test_blocked_file=_se_test_blocked_file@16")
extern "C" void __stdcall se_test_blocked_file(void*, void*, const char* path, int)
{
    std::string out;
    for (auto n : { L"S4CheatMenu.asi", L"s4cheatmenu.ASI" }) out += S4Blocked(n) ? '1' : '0';
    out += '|';
    for (auto n : { L"S4_Main.exe", L"S4ModApi.dll", L"S3Tribes.asi", L"Settlers4.Module.dll" }) out += S4Blocked(n) ? '1' : '0';
    Write(path, out);
}

// rundll32 entry: the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
#pragma comment(linker, "/EXPORT:se_test_cheats_file=_se_test_cheats_file@16")
extern "C" void __stdcall se_test_cheats_file(void*, void*, const char* path, int)
{
    FILE* f = nullptr;
    if (fopen_s(&f, path, "wb") || !f) return;
    auto out = se::CheatsJson(S4Make());
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}
