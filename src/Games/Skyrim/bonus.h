// The trainer's permanent bonuses (Unlimited Carry, Speed, Water Breathing, Regeneration, Unarmed Damage are permanent
// actor-value modifiers in the mod) come out of the player for the length of a save and go back after it, so no save
// ever holds them: without the mod's co-save nothing would tell a later load what was added. No game types: the offline test drives it.
#pragma once
#include <array>
#include <cstdint>

namespace Bonus
{
    // apply() moves the bonuses to what State asks for (ApplyCarry/ApplySpeed/ApplyBreath/ApplyRegen/ApplyUnarmed); it must not throw.
    template <class S, class Apply, class Save> auto WithoutBonuses(S& s, Apply apply, Save save)
    {
        struct Back
        {
            S& s; Apply& apply; bool carry, breath; std::int32_t speed; std::array<std::int32_t, 3> regen; std::int32_t unarmed;
            ~Back() { s.unlimitedCarry = carry; s.waterBreathing = breath; s.speedPct = speed; s.regenPct = regen; s.unarmedBonus = unarmed; apply(); }
        } back{ s, apply, s.unlimitedCarry, s.waterBreathing, s.speedPct, s.regenPct, s.unarmedBonus };
        s.unlimitedCarry = false; s.waterBreathing = false; s.speedPct = 100; s.regenPct = { 100, 100, 100 }; s.unarmedBonus = 0;
        apply();
        return save(); // Back puts the bonuses back after the save returned (also if it throws)
    }
}
