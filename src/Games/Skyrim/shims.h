// What SKSE gave the Skyrim Cheat Menu's cheat code, done without SKSE (see shims.cpp; the shared part in SkseShared).
#pragma once
#include "../SkseShared/shims_common.h"

namespace Shims
{
    void PollCrosshair();         // replaces SKSE's CrosshairRefEvent: Cheats::OnCrosshair when the target changes
}
