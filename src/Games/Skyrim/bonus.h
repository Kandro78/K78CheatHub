// The trainer's permanent bonuses (Unlimited Carry, Speed, Water Breathing are permanent actor-value modifiers in the
// mod) come out of the player for the length of a save and go back after it, so no save ever holds them: without
// the mod's co-save nothing would tell a later load what was added. No game types: the offline test drives it.
#pragma once
#include <cstdint>

namespace Bonus
{
    // apply() moves the bonuses to what State asks for (the mod's ApplyCarry/ApplySpeed/ApplyBreath); it must not throw.
    template <class S, class Apply, class Save> auto WithoutBonuses(S& s, Apply apply, Save save)
    {
        struct Back
        {
            S& s; Apply& apply; bool carry, breath; std::int32_t speed;
            ~Back() { s.unlimitedCarry = carry; s.waterBreathing = breath; s.speedPct = speed; apply(); }
        } back{ s, apply, s.unlimitedCarry, s.waterBreathing, s.speedPct };
        s.unlimitedCarry = false; s.waterBreathing = false; s.speedPct = 100;
        apply();
        return save(); // Back puts the bonuses back after the save returned (also if it throws)
    }
}
