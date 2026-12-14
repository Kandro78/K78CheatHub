// What SKSE gave the Skyrim Cheat Menu's cheat code, done without SKSE (see shims.cpp; the shared part in SkseShared).
#pragma once
#include "../SkseShared/shims_common.h"

namespace Shims
{
    void PollCrosshair();         // replaces SKSE's CrosshairRefEvent: Cheats::OnCrosshair when the target changes
    void HookUseSkill();          // hooks PlayerCharacter::UseSkill (vtable 0xF7 on 1.7.104) for State::skillXpMult
}
