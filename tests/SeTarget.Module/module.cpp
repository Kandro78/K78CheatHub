// SeTarget.Module.dll: SeHost with a fake game for SeTarget.exe. Rows of every kind record their thread in the exe's
// `se_target` export; the game state is the exe's `se_target.state`; `fake.crash` writes to address 0.
// Optional refuse.txt beside the DLL: line 1 allowed exe versions, line 2 blocked modules (comma-separated,
// '*' wildcards); without it SeTarget's 1.2.3.4 is allowed and nothing is blocked.
// se_test_* exports drive SeHost's pure refuse helpers from the tests (loaded into the test process, nothing started).
#include <windows.h>
#include <fstream>
#include <sstream>
#include "host.h"
#include "json.h"
#include "../SeTarget/shared.h"

static SeShared* T() { static auto t = (SeShared*)GetProcAddress(GetModuleHandleW(nullptr), "se_target"); return t; }
static void Rec() { T()->rowTid = GetCurrentThreadId(); }
static double g_number = 1;
static volatile LONG g_frameCalls; // calls of the "count" frame step, and the last state it saw
static std::string g_frameState;
static bool g_stepFail = false;    // "frame-fail" makes the "boom" step throw (it names fake.toggle)
static bool g_numberFail = false;  // "number-fail" makes the "numboom" step throw (it names fake.number)

static se::Game Make()
{
    // SETARGET_MAKE_FAIL in the target's environment: the module can't start (an adapter's make() faulting).
    if (GetEnvironmentVariableW(L"SETARGET_MAKE_FAIL", nullptr, 0)) throw std::runtime_error("make test failure");
    se::Game g;
    g.name = "SeTarget";
    g.version = [] { return std::string("1.2.3.4"); };
    g.state = [] { return std::string(T()->state ? "Loading" : "Running"); };

    se::Row toggle{ "fake.toggle", "Toggle", "Fake", "runs every frame while on" };
    toggle.run = [](double) { Rec(); InterlockedIncrement(&T()->runs); };
    toggle.off = [] { InterlockedIncrement(&T()->offs); };

    se::Row number{ "fake.number", "Number", "Fake" };
    number.kind = se::Number; number.min = 0; number.max = 10; number.def = 1;
    number.run = [](double v) { Rec(); if (v == 9) throw se::InputError("not now"); g_number = v; }; // 9: refused by game state
    number.off = [] { g_number = 1; };
    number.read = []() -> std::optional<double> { return g_number; };

    se::Row action{ "fake.action", "Action", "Fake" };
    action.kind = se::Action; action.verbs = { "Go", "Bad" }; action.argsHint = "Text=text";
    action.act = [](double verb, const std::string& args, const std::string&) -> std::string {
        Rec();
        if (verb == 1) throw se::InputError("bad input");
        return "did " + args;
    };

    se::Row list{ "fake.list", "List", "Fake" };
    list.kind = se::List; list.verbs = { "Pick" };
    list.entries = [](const std::string& key) {
        Rec();
        if (key == "bad") throw se::InputError("bad key");
        return std::vector<se::Entry>{ { "a", "Alpha" }, { "b", "St\xE4rke" } }; // a code-page text, as old games hand out
    };
    list.act = [](double, const std::string&, const std::string& key) { Rec(); return "picked " + key; };

    se::Row info{ "fake.info", "Info", "Fake" };
    info.kind = se::Info;
    info.entries = [](const std::string&) { Rec(); return std::vector<se::Entry>{ { "tid", std::to_string(GetCurrentThreadId()) } }; };

    se::Row crash{ "fake.crash", "Crash", "Fake" };
    crash.kind = se::Action;
    crash.run = [](double) { *(volatile int*)nullptr = 1; };

    se::Row badList{ "fake.badlist", "Bad list", "Fake" };
    badList.kind = se::List;
    badList.entries = [](const std::string&) -> std::vector<se::Entry> { *(volatile int*)nullptr = 1; return {}; };

    g.rows = { toggle, number, action, list, info, crash, badList };
    static double sx = 10, sy = 20, sz = 30;
    static std::string sArea = "ow";
    se::AddSavedPositions(g.rows, "fake.savepos", "fake.saved", "Fake", L"SeTarget.positions.txt",
        []() -> se::Spot { Rec(); return { sArea, "Outdoors", sx, sy, sz, "" }; },
        [](const se::Spot& s) -> std::string {
            Rec();
            if (s.area != sArea) throw se::InputError("wrong area");
            sx = s.x; sy = s.y; sz = s.z;
            return "went " + se::NumStr(s.x);
        });
    g.items = [] { return std::vector<std::string>{ "Sword", "Shield" }; };
    // "probe" answers with a done line, "probe-fail" throws, anything else gets no reply.
    g.extra = [](const std::string& line) -> std::string {
        se::json::Value m;
        se::json::Parser::Parse(line, m);
        if (m.str("Type") == "probe-fail") throw std::runtime_error("boom");
        if (m.str("Type") == "frame-fail") { g_stepFail = true; return ""; }
        if (m.str("Type") == "number-fail") { g_numberFail = true; return ""; }
        if (m.str("Type") == "number")
            return se::json::Object().str("Type", "done").str("CheatId", "number").str("Text", std::to_string(int(g_number))).done();
        if (m.str("Type") == "frames")
            return se::json::Object().str("Type", "done").str("CheatId", "frames").str("Text", std::to_string(g_frameCalls) + " " + g_frameState).done();
        if (m.str("Type") != "probe") return "";
        return se::json::Object().str("Type", "done").str("CheatId", "extra").str("Text", "probe " + m.str("Text")).done();
    };
    g.frame = {
        { "boom", { "fake.toggle" }, [](const std::string&) { if (g_stepFail) throw std::runtime_error("step failed"); } },
        { "numboom", { "fake.number" }, [](const std::string&) { if (g_numberFail) throw std::runtime_error("number step failed"); } },
        { "count", {}, [](const std::string& state) { InterlockedIncrement(&g_frameCalls); g_frameState = state; } },
    };
    return g;
}

static std::vector<std::wstring> Split(const std::wstring& s)
{
    std::vector<std::wstring> out;
    std::wstringstream ss(s);
    for (std::wstring p; std::getline(ss, p, L',');) if (!p.empty()) out.push_back(p);
    return out;
}

static se::Refuse ReadRefuse()
{
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&Make, &self);
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(self, buf, MAX_PATH);
    std::wstring dir(buf);
    dir.erase(dir.find_last_of(L"\\/") + 1);
    std::wifstream f(dir + L"refuse.txt");
    if (!f) return { { L"1.2.3.4" }, {} };
    std::wstring versions, blocked;
    std::getline(f, versions); std::getline(f, blocked);
    return { Split(versions), Split(blocked) };
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    return se::Start(pipeName, Make, [] { return (void*)GetProcAddress(GetModuleHandleW(nullptr), "Frame"); }, ReadRefuse());
}

extern "C" __declspec(dllexport) int __cdecl se_test_version_allowed(const wchar_t* found, const wchar_t* versions)
{
    return se::VersionAllowed(found, { Split(versions), {} }) ? 1 : 0;
}

// Writes the blocked module's name (or "") to out.
extern "C" __declspec(dllexport) void __cdecl se_test_blocked(const wchar_t* loaded, const wchar_t* blocked, wchar_t* out, int n)
{
    auto hit = se::BlockedModuleLoaded(Split(loaded), { {}, Split(blocked) });
    wcsncpy_s(out, n, hit ? hit->c_str() : L"", _TRUNCATE);
}
