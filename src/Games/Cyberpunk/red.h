// The RED4ext SDK (header-only) with our own address resolver: every relocated function the SDK calls is looked up by
// its hash in the game's own bin\x64\cyberpunk2077_addresses.json (addresses.cpp), so RED4ext.dll is not needed.
// Include this before any other RED4ext header, in every file that uses the SDK (the override must be the same everywhere).
#pragma once
#include <cstdint>
#include <type_traits>
#include <RED4ext/Detail/Memory.hpp>

namespace cp { uintptr_t Resolve(uint32_t hash); }

template<>
struct RED4ext::Detail::AddressResolverOverride<uint32_t> : std::true_type
{
    inline static uintptr_t Resolve(uint32_t aHash) { return cp::Resolve(aHash); }
};

#include <RED4ext/RED4ext.hpp>
#include <RED4ext/Scripting/Natives/ScriptGameInstance.hpp>
#include <RED4ext/Scripting/Natives/Vector4.hpp>
#include <RED4ext/Scripting/Natives/EngineTime.hpp>
#include <RED4ext/Scripting/Natives/Generated/game/StatsObjectID.hpp>
