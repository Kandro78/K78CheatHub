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
        std::string s = se::ModuleDir();
        if (!s.empty() && (s.back() == '\\' || s.back() == '/')) s.pop_back();
        return s;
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

    constexpr unsigned char SAVE_IMPL_START[16]{ 0x44, 0x89, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 };
    constexpr unsigned char MAIN_LOOP_START[16]{ 0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x30 };

    void HookSaveImpl(SaveFn detour, SaveFn& orig, unsigned long& mainTid, const char* mismatch)
    {
        auto fn = reinterpret_cast<unsigned char*>(REL::ID(35727).address());
        if (std::memcmp(fn, SAVE_IMPL_START, sizeof SAVE_IMPL_START) != 0) throw std::runtime_error(mismatch);
        mainTid = GetCurrentThreadId();
        if (!se::Detour(fn, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&orig))) throw std::runtime_error("save hook failed");
        se::Log("save hook at Save_Impl");
    }

    void* ResolveMainLoop()
    {
        if (!std::filesystem::exists(L"Data/SKSE/Plugins/versionlib-1-7-104-0.bin"))
        {
            se::Log("refused: the Address Library (Data\\SKSE\\Plugins\\versionlib-1-7-104-0.bin) is not in the game folder");
            return nullptr;
        }
        auto fn = reinterpret_cast<unsigned char*>(REL::ID(36564).address());
        if (std::memcmp(fn, MAIN_LOOP_START, sizeof MAIN_LOOP_START) != 0)
        {
            se::Log(std::format("refused: id 36564 at {} does not start like the main-loop body (hooked by another mod or not 1.7.104's)", (const void*)fn));
            return nullptr;
        }
        return fn;
    }

    namespace
    {
        std::pair<std::string, std::string> CurrentArea(RE::PlayerCharacter* p)
        {
            if (auto* ws = p->GetWorldspace())
                return { std::format("ws:{:08X}", ws->GetFormID()), ws->GetName() ? ws->GetName() : "" };
            if (auto* c = p->GetParentCell())
                return { std::format("cell:{:08X}", c->GetFormID()), c->GetName() ? c->GetName() : "" };
            throw se::InputError("load a save first");
        }
    }

    void AddSavedPositions(std::vector<se::Row>& rows, const std::string& prefix, const std::string& tab, const wchar_t* fileName)
    {
        se::AddSavedPositions(rows, prefix + "savepos", prefix + "saved", tab, fileName,
            []() -> se::Spot {
                auto* p = RE::PlayerCharacter::GetSingleton();
                if (!p || !p->GetParentCell()) throw se::InputError("load a save first");
                auto [area, lbl] = CurrentArea(p);
                auto pos = p->GetPosition();
                return { area, lbl, pos.x, pos.y, pos.z, "" };
            },
            [](const se::Spot& s) -> std::string {
                auto* p = RE::PlayerCharacter::GetSingleton();
                if (!p || !p->GetParentCell()) throw se::InputError("load a save first");
                auto [area, _] = CurrentArea(p);
                if (!s.area.empty() && area != s.area)
                    throw se::InputError("enter " + (s.areaLabel.empty() ? s.area : s.areaLabel) + " first");
                p->SetPosition({ static_cast<float>(s.x), static_cast<float>(s.y), static_cast<float>(s.z) }, true);
                return "";
            });
    }
}
