// SKSE replacements both CommonLib modules (Skyrim, Enderal) use; compiled into each with that mod's PCH.
// - log folder (Documents\My Games\...\SKSE): the module's own log;
// - messaging kPostLoadGame: the game's own TESLoadGameEvent.
#include "shims_common.h"
#include "host.h"
#include <atomic>
#include <spdlog/sinks/callback_sink.h>

namespace Shims
{
    std::string ModuleDir()
    {
        HMODULE self = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&ModuleDir, &self);
        char path[MAX_PATH]{};
        GetModuleFileNameA(self, path, MAX_PATH); // shortcut: ANSI path, a folder outside the code page would fail; fine for this private app
        std::string s = path;
        return s.substr(0, s.find_last_of("\\/"));
    }

    void InitLog()
    {
        auto sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg& m) {
            se::Log("cheats: " + std::string(m.payload.data(), m.payload.size()));
        });
        auto log = std::make_shared<spdlog::logger>("global log"s, std::move(sink));
        log->set_level(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
    }

    namespace
    {
        std::atomic<bool> g_loaded{ false };

        // TESLoadGameEvent has no members CommonLib knows; the pointer is all we need.
        class LoadSink : public RE::BSTEventSink<RE::TESLoadGameEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESLoadGameEvent*, RE::BSTEventSource<RE::TESLoadGameEvent>*) override
            {
                g_loaded = true;
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void WatchLoads()
    {
        static LoadSink sink;
        if (auto holder = RE::ScriptEventSourceHolder::GetSingleton()) holder->AddEventSink<RE::TESLoadGameEvent>(&sink);
        else se::Log("no script event source: save loads are seen only through the main menu");
    }

    bool TakeLoaded() { return g_loaded.exchange(false); }

    std::string StateNow()
    {
        auto ui = RE::UI::GetSingleton();
        auto player = RE::PlayerCharacter::GetSingleton();
        if (!ui || !player || ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) return "TitleScreen";
        if (ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || !player->GetParentCell() || !player->Is3DLoaded()) return "Loading";
        return "Running";
    }
}
