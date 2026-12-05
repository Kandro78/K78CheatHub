// Skyrim.Module.Test.dll only (never packaged): the row table for SkyrimTests.Skyrim_RowsCoverMenu, without starting
// anything or touching the game: "id\tkind\ttab\tlabel\n" per row into buf, returns the byte count (-1 if it does not fit).
#include "host.h"

se::Game SkyrimMake();

extern "C" __declspec(dllexport) int __cdecl se_test_rows(char* buf, int n)
{
    std::string out;
    for (auto& r : SkyrimMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\n";
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}

// Bookkeeping of the permanent bonuses across saves and loads (Bonus::WithoutBonuses plus the adapter's rule that a
// load forgets what was applied), on a stand-in player with the mod's ApplyDelta logic. 0 = pass, else the failed check.
#include "bonus.h"
namespace
{
    struct FakeState { bool unlimitedCarry = false, waterBreathing = false; std::int32_t speedPct = 100; float appliedCarry = 0, appliedSpeed = 0, appliedBreath = 0; };
    struct Values { float carry = 300, speed = 100, breath = 0; };
    void Delta(float& av, float target, float& applied) { if (target != applied) { av += target - applied; applied = target; } } // Cheats.cpp ApplyDelta
    void Apply(FakeState& s, Values& v)
    {
        Delta(v.carry, s.unlimitedCarry ? 100000.0f : 0.0f, s.appliedCarry);
        Delta(v.speed, static_cast<float>(s.speedPct - 100), s.appliedSpeed);
        Delta(v.breath, s.waterBreathing ? 1.0f : 0.0f, s.appliedBreath);
    }
}

extern "C" __declspec(dllexport) int __cdecl se_test_bonus()
{
    const Values base;
    FakeState s; Values player;
    s.unlimitedCarry = s.waterBreathing = true; s.speedPct = 200;
    Apply(s, player);
    for (int i = 0; i < 3; i++)
    {
        Values file;
        bool ok = Bonus::WithoutBonuses(s, [&] { Apply(s, player); }, [&] { file = player; return true; });
        if (!ok) return 1;
        if (file.carry != base.carry || file.speed != base.speed || file.breath != base.breath) return 2; // the save holds no bonus
        if (player.carry != base.carry + 100000 || player.speed != 200 || player.breath != 1) return 3;    // back on after the save
        player = file;                                                                                     // load that save
        s.appliedCarry = s.appliedSpeed = s.appliedBreath = 0;                                             // ForgetApplied
        Apply(s, player);
        if (player.carry != base.carry + 100000 || player.speed != 200 || player.breath != 1) return 4;    // one stack, not i+2
    }
    s.unlimitedCarry = s.waterBreathing = false; s.speedPct = 100;
    Apply(s, player);
    if (player.carry != base.carry || player.speed != base.speed || player.breath != base.breath) return 5; // off: back to base
    return 0;
}

// The Skyrim module's refusal check for an Enderal game folder (SkyrimTests.Skyrim_RefusesInEnderalFolder): 1 = Enderal.
bool SkyrimIsEnderalFolder(const wchar_t* gameDir);
extern "C" __declspec(dllexport) int __cdecl se_test_is_enderal(const wchar_t* gameDir) { return SkyrimIsEnderalFolder(gameDir) ? 1 : 0; }

// the hello's Cheats JSON array (SeHost's own serialiser), for the hub's cheat-text list (tests\CheatTexts.cs)
extern "C" __declspec(dllexport) int __cdecl se_test_cheats(char* buf, int n)
{
    auto out = se::CheatsJson(SkyrimMake());
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}
