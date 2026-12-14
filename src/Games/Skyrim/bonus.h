// The trainer's permanent bonuses (Unlimited Carry, Speed, Water Breathing, Regeneration, Unarmed Damage are permanent
// actor-value modifiers in the mod) come out of the player for the length of a save and go back after it, so no save
// ever holds them: without the mod's co-save nothing would tell a later load what was added. No game types: the offline test drives it.
#pragma once
#include <array>
#include <cstdint>

namespace Bonus
{
    inline constexpr std::array<std::int32_t, 27> DEF_TUNED_AV{
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 100, 100, 100,
        0, 0, 0, 0,
        0, 0, 0, 0, 0,
        0, 0, 0, 0, 0
    };
    inline constexpr std::array<std::int32_t, 43> DEF_RULES{
        10, 5, 100, 5, 100, 100, 100, 100, 100, 600, 100, 100, 100,
        80, 100, 100, 33, 35, 5, 100, 100, 33, 3, 100, 50,
        100, 2, 100, 90, 0, 100, 100,
        220, 280, 1, 2100,
        0, 3, 10, 30, 100, 100, 100
    };

    // apply() moves the bonuses to what State asks for; it must not throw.
    template <class S, class Apply, class Save> auto WithoutBonuses(S& s, Apply apply, Save save)
    {
        struct Back
        {
            S& s; Apply& apply;
            bool carry, breath, waterWalk;
            std::int32_t carryBonus, speed;
            std::array<std::int32_t, 3> regen;
            std::int32_t unarmed, timeScale, scale;
            std::array<std::int32_t, 27> tunedAv;
            std::array<std::int32_t, 43> rules;
            ~Back()
            {
                s.unlimitedCarry = carry; s.waterBreathing = breath; s.waterWalking = waterWalk;
                s.carryBonus = carryBonus; s.speedPct = speed; s.regenPct = regen;
                s.unarmedBonus = unarmed; s.timeScale = timeScale; s.playerScalePct = scale;
                s.tunedAv = tunedAv; s.rules = rules;
                apply();
            }
        } back{ s, apply, s.unlimitedCarry, s.waterBreathing, s.waterWalking, s.carryBonus,
            s.speedPct, s.regenPct, s.unarmedBonus, s.timeScale, s.playerScalePct, s.tunedAv, s.rules };
        s.unlimitedCarry = false; s.waterBreathing = false; s.waterWalking = false;
        s.carryBonus = 0; s.speedPct = 100; s.regenPct = { 100, 100, 100 };
        s.unarmedBonus = 0; s.timeScale = 20; s.playerScalePct = 100;
        s.tunedAv = DEF_TUNED_AV; s.rules = DEF_RULES;
        apply();
        return save(); // Back puts the bonuses back after the save returned (also if it throws)
    }
}
