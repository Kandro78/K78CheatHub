// SeHost: the shared native host of the script-extender family (Skyrim, Enderal, FNV, FO3, FO4 modules).
// A port of src/Lua/host.lua (protocol, pending sets, continuous toggles, hotkeys, paused on state change,
// report_game_values) over the LuaBridge pipe, driven by one MinHook detour on the game's per-frame function.
// Every row call runs on the thread that calls the frame function, under SEH: a faulting row is marked broken.
#pragma once
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace se
{
    // Kinds as Trainer.Core's CheatKind.
    enum Kind { Toggle = 0, Number = 1, Action = 2, List = 3, Info = 4 };

    // A list or info entry; sent as "key\tlabel".
    struct Entry { std::string key, label; };

    // Thrown by a row for bad input (actions and lists): reported as an error, the row stays usable.
    // Any other exception or an SEH fault marks the row broken.
    struct InputError : std::runtime_error { using std::runtime_error::runtime_error; };

    struct Row
    {
        std::string id, label, tab, desc; // desc: the tooltip
        int kind = Toggle;
        double min = 0, max = 0, step = 0; // clamped to min..max when max > min (toggles are 0..1); step is not sent (the app has none)
        std::vector<std::string> options;  // Number: pick list "Label=value"; Action: "Label=args"
        std::string argsHint;              // Action: input fields "Label=key;Label=key"
        std::optional<double> def;         // Number: the app's Reset value
        std::vector<std::string> verbs;    // Action/List: one button per verb, its index is the value
        std::string listParent;            // List: the row whose selected key comes with a list request
        std::function<void(double)> run;   // Toggle (1 each frame while on), Number (the new value once), Action/List (the verb)
        // Action/List with text input or a selected key: used instead of run when set; a non-empty result is the "done" text.
        std::function<std::string(double verb, const std::string& args, const std::string& key)> act;
        std::function<void()> off;         // Toggle switched off / leaving Running; Number back to normal on disconnect
        std::function<std::optional<double>()> read; // the game's own value, shown on entering Running
        std::function<std::vector<Entry>(const std::string& key)> entries; // List and Info rows
    };

    struct Step { std::string name; std::vector<std::string> rows; std::function<void(const std::string& state)> run; };

    // A plain MinHook detour for a module's own extra hooks, after Start's checks passed (e.g. from a frame step);
    // *original gets the trampoline before the hook goes live. false (and a log line) when it failed.
    bool Detour(void* target, void* detour, void** original);

    struct Game
    {
        std::string name;
        std::function<std::string()> version;
        std::function<std::string()> state; // "Running", or a reason text sent as the paused state
        std::vector<Row> rows;
        // Optional, as host.lua's game.items: item names sent in the hello's Items (left out when it throws).
        std::function<std::vector<std::string>()> items;
        // Optional, as host.lua's game.extra: gets each message whose Type the host doesn't know (the raw JSON line)
        // and returns a JSON reply to send, or "" for none; a throw or fault is sent as an error "<Type>: <text>".
        std::function<std::string(const std::string& line)> extra;
        // Optional per-frame work: each step runs once per frame, in order, with the state just read, after a state
        // change switched rows off and before queued rows and toggles run (state() itself can be called several
        // times a frame). A step that throws or faults is logged, sent to the app as an error "<name> stopped: ..."
        // and dropped; the other steps keep running, and the rows it names ("*" = every row) are marked broken.
        std::vector<Step> frame;
    };

    // Refuse checks, both lists with '*' wildcards, case-insensitive. The process exe's version (VS_FIXEDFILEINFO,
    // "a.b.c.d") must match one of exeVersions (an empty list allows none); no loaded module may match blockedModules.
    struct Refuse { std::vector<std::wstring> exeVersions; std::vector<std::wstring> blockedModules; };

    bool VersionAllowed(const std::wstring& found, const Refuse& r);
    std::optional<std::wstring> BlockedModuleLoaded(const std::vector<std::wstring>& loaded, const Refuse& r);
    std::wstring ExeVersion();                 // "" when the exe has no version resource
    std::vector<std::wstring> LoadedModules(); // base names

    // The module's trainer_start: 0 started, 1 already running, 2 refused or failed (nothing left hooked).
    // Order: checks, resolveFrame() (only after the checks pass), the pipe (started once per process), the detour. make() runs on the first frame.
    // The detour is a thunk that saves every volatile register, the flags and the x87/SSE/AVX/AVX-512 state (XSAVE),
    // runs the host and jumps to the original with all of them as the caller left them, so frameFn may have any
    // signature and calling convention (see BuildThunk in frame.cpp).
    // The host runs before the original on each call. Only the first thread that calls frameFn after the hook is
    // served (later calls from other threads pass straight through), so frameFn must be a main-thread function.
    int Start(const char* pipeName, Game (*make)(), void* (*resolveFrame)(), Refuse checks);

    // The hello's Cheats JSON array for these rows, as the host sends it (the offline row tests in the .Test.dll builds).
    std::string CheatsJson(Game g);

    // One line to <module dir>\<module name>.log (the DLL that links SeHost).
    void Log(const std::string& line);
}
