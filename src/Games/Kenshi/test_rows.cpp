// Kenshi.Module.Test.dll only (never packaged): the row table and the refuse list for KenshiTests, without starting
// anything, loading Kenshi.Cheats.dll or touching a game. Text exports write into buf and return the byte count
// (-1 if it does not fit).
#include "host.h"
#include <cstring>

se::Game KenshiMake();
std::optional<std::wstring> KenshiBlocked(const std::wstring& name);
int KenshiOffBeforeLoad();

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
    for (auto& r : KenshiMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\n";
    return Put(out, buf, n);
}

// "id\tdesc\n" per row (the tooltip)
extern "C" __declspec(dllexport) int __cdecl se_test_descs(char* buf, int n)
{
    std::string out;
    for (auto& r : KenshiMake().rows) out += r.id + "\t" + r.desc + "\n";
    return Put(out, buf, n);
}

// 1 when a loaded DLL of this name makes trainer_start refuse
extern "C" __declspec(dllexport) int __cdecl se_test_blocked(const wchar_t* name) { return KenshiBlocked(name) ? 1 : 0; }

int KenshiBlockedLate();
int KenshiSpeedOff();
std::string KenshiSites();

// 0 = the cheats step threw naming RE_Kenshi.dll and never loaded Kenshi.Cheats.dll
extern "C" __declspec(dllexport) int __cdecl se_test_blocked_late() { return KenshiBlockedLate(); }

// 0 = Game speed's off did nothing untouched, and set x1 after a set
extern "C" __declspec(dllexport) int __cdecl se_test_speed_off() { return KenshiSpeedOff(); }

// the PE stamp and size, then every checked site (name, rva, bytes), tab-separated
extern "C" __declspec(dllexport) int __cdecl se_test_sites(char* buf, int n) { return Put(KenshiSites(), buf, n); }

// rows switched off before Kenshi.Cheats.dll loaded: how many threw (0 = none would be marked broken)
extern "C" __declspec(dllexport) int __cdecl se_test_off_unloaded() { return KenshiOffBeforeLoad(); }

// the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
extern "C" __declspec(dllexport) int __cdecl se_test_cheats(char* buf, int n)
{
    auto out = se::CheatsJson(KenshiMake());
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}
