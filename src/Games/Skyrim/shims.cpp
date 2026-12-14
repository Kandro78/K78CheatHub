// SKSE replacements for the cheat code. The mod got these from SKSE; here they come from the game itself:
// - task queue (AddTask/AddUITask): not needed, every row already runs on the main thread (SeHost's frame detour);
// - messaging (kDataLoaded, kPostLoadGame, kNewGame): the first Running frame, the game's TESLoadGameEvent, the main menu;
// - serialization (the CMST co-save): dropped, the app keeps the toggles and the module re-applies them after a load;
// - CrosshairRefEvent (an SKSE hook): polled from the crosshair data each frame;
// - log folder (Documents\My Games\...\SKSE): the module's own log (with the load sink in SkseShared\shims_common.cpp).
#include "shims.h"
#include "Cheats.h"
#include "Lang.h"

namespace Lang
{
    std::string TrainerTextDir() { return Shims::ModuleDir(); }
}

namespace Shims
{
    void PollCrosshair()
    {
        static RE::ObjectRefHandle last;
        auto& s = Cheats::Get();
        auto pick = RE::CrosshairPickData::GetSingleton();
        if (!pick || (!s.autoUnlock && !s.openClawDoors)) { last = {}; return; }
        const auto handle = pick->GetActiveTarget();
        if (handle == last) return;
        last = handle;
        if (auto ref = handle.get()) Cheats::OnCrosshair(ref.get());
    }

    void HookUseSkill()
    {
        using UseSkill_t = void(RE::PlayerCharacter*, RE::ActorValue, float, RE::TESForm*, std::uint32_t);
        static REL::Relocation<UseSkill_t> orig;
        static bool hooked = false;
        if (hooked) return;
        REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
        orig = vtbl.write_vfunc(0xF7, +[](RE::PlayerCharacter* self, RE::ActorValue skill, float pts, RE::TESForm* src, std::uint32_t act) {
            const float mult = Cheats::EffectiveSkillXpMult();
            if (mult <= 0.0f) return;
            orig(self, skill, pts * mult, src, act);
        });
        hooked = true;
    }
}
