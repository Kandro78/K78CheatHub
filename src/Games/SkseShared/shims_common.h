// What SKSE gave a cheat menu's code, done without SKSE: the parts the Skyrim and Enderal modules share (shims_common.cpp).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace se { struct Row; }

namespace Shims
{
    using SaveFn = bool (*)(void*, std::int32_t, std::uint32_t, const char*);

    std::string ModuleDir();      // the folder of the module DLL
    void InitLog();               // the cheats' spdlog lines go to the module log (SKSE's log folder is never touched)
    void WatchLoads();            // TESLoadGameEvent sink: replaces SKSE's kPostLoadGame message
    bool TakeLoaded();            // true once after each save load
    // TitleScreen: no UI/player or the Main Menu open; Loading: the Loading Menu open, no parent cell or the player not
    // 3D-loaded; else Running (also while a menu pauses the game).
    std::string StateNow();
    void HookSaveImpl(SaveFn detour, SaveFn& orig, unsigned long& mainTid, const char* mismatch);
    void* ResolveMainLoop();
    void AddSavedPositions(std::vector<se::Row>& rows, const std::string& prefix, const std::string& tab, const wchar_t* fileName);
}
