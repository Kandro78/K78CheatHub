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
    struct FakeState
    {
        bool unlimitedCarry = false, waterBreathing = false, waterWalking = false;
        std::int32_t carryBonus = 0;
        std::int32_t speedPct = 100;
        std::array<std::int32_t, 3> regenPct{ 100, 100, 100 };
        std::int32_t unarmedBonus = 0;
        std::int32_t timeScale = 20, playerScalePct = 100;
        std::array<std::int32_t, 27> tunedAv = Bonus::DEF_TUNED_AV;
        std::array<std::int32_t, 43> rules = Bonus::DEF_RULES;
        float appliedCarry = 0, appliedCarryBonus = 0, appliedWaterWalk = 0, appliedSpeed = 0, appliedBreath = 0;
        std::array<float, 3> appliedRegen{};
        float appliedUnarmed = 0;
        std::array<float, 27> appliedTunedAv{};
    };
    struct Values
    {
        float carry = 300, speed = 100, breath = 0, waterWalk = 0, magicRes = 0, dragonDays = 3;
        std::array<float, 3> regen{ 100, 100, 100 };
        float unarmed = 4, timeScale = 20, scale = 100;
    };
    void Delta(float& av, float target, float& applied) { if (target != applied) { av += target - applied; applied = target; } } // Cheats.cpp ApplyDelta
    void Apply(FakeState& s, Values& v)
    {
        Delta(v.carry, s.unlimitedCarry ? 100000.0f : 0.0f, s.appliedCarry);
        Delta(v.carry, static_cast<float>(s.carryBonus), s.appliedCarryBonus);
        Delta(v.waterWalk, s.waterWalking ? 1.0f : 0.0f, s.appliedWaterWalk);
        Delta(v.speed, static_cast<float>(s.speedPct - 100), s.appliedSpeed);
        Delta(v.breath, s.waterBreathing ? 1.0f : 0.0f, s.appliedBreath);
        for (std::size_t i = 0; i < 3; ++i) Delta(v.regen[i], static_cast<float>(s.regenPct[i] - 100), s.appliedRegen[i]);
        Delta(v.unarmed, static_cast<float>(s.unarmedBonus), s.appliedUnarmed);
        Delta(v.magicRes, static_cast<float>(s.tunedAv[0]), s.appliedTunedAv[0]);
        v.dragonDays = static_cast<float>(s.rules[37]);
        v.timeScale = static_cast<float>(s.timeScale);
        v.scale = static_cast<float>(s.playerScalePct);
    }
    bool Eq(const Values& a, const Values& b)
    {
        return a.carry == b.carry && a.speed == b.speed && a.breath == b.breath && a.waterWalk == b.waterWalk
            && a.magicRes == b.magicRes && a.dragonDays == b.dragonDays
            && a.regen == b.regen && a.unarmed == b.unarmed && a.timeScale == b.timeScale && a.scale == b.scale;
    }
}

extern "C" __declspec(dllexport) int __cdecl se_test_bonus()
{
    const Values base;
    const Values boosted{ base.carry + 100300, 200, 1, 1, 50, 14, { 500, 300, 200 }, base.unarmed + 50, 60, 130 };
    FakeState s; Values player;
    s.unlimitedCarry = s.waterBreathing = s.waterWalking = true; s.carryBonus = 300;
    s.speedPct = 200; s.regenPct = { 500, 300, 200 }; s.unarmedBonus = 50; s.timeScale = 60; s.playerScalePct = 130;
    s.tunedAv[0] = 50; s.rules[37] = 14;
    Apply(s, player);
    for (int i = 0; i < 3; i++)
    {
        Values file;
        bool ok = Bonus::WithoutBonuses(s, [&] { Apply(s, player); }, [&] { file = player; return true; });
        if (!ok) return 1;
        if (!Eq(file, base)) return 2;       // the save holds no bonus
        if (!Eq(player, boosted)) return 3;  // back on after the save
        player = file;                       // load that save
        s.appliedCarry = s.appliedCarryBonus = s.appliedWaterWalk = s.appliedSpeed = s.appliedBreath = s.appliedUnarmed = 0;
        s.appliedRegen = {};                 // ForgetApplied
        s.appliedTunedAv = {};
        Apply(s, player);
        if (!Eq(player, boosted)) return 4;  // one stack, not i+2
    }
    s.unlimitedCarry = s.waterBreathing = s.waterWalking = false; s.carryBonus = 0;
    s.speedPct = 100; s.regenPct = { 100, 100, 100 }; s.unarmedBonus = 0; s.timeScale = 20; s.playerScalePct = 100;
    s.tunedAv = Bonus::DEF_TUNED_AV; s.rules = Bonus::DEF_RULES;
    Apply(s, player);
    if (!Eq(player, base)) return 5; // off: back to base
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
