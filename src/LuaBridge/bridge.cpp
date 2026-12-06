// LuaBridge.dll: started by the bootstrap's native route (int Start(const char* pipeName)). Hooks the exports named in
// bridge.txt (next to this DLL: Lua module, Lua version, exports, comma-separated) with MinHook; the outermost hooked
// call on a thread is a frame: the first one in each Lua state sets the trainer globals and runs lua\init.lua; in the served state (the newest
// whose trainer_ready() is true) each one hands queued pipe lines to trainer_recv(line) and then calls trainer_tick().
// Lua errors go to bridge.log, never into the game's call.
#include <windows.h>
#include <MinHook.h>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
#include "lua_api.h"
#include "pdb.h"

bool PipeStart(const std::string& name);
void PipeSend(const char* s, size_t n);
void PipeTake(std::vector<std::string>& out);
bool KeyDown(const char* name);
std::string AbsHookCreate(void* target, void* detour, void** orig);
void AbsHookRemoveAll();

static std::wstring g_dir; // ends with '\'
static LuaApi api;
static volatile LONG g_started;
static int g_gen;      // states set up so far (TRAINER_GEN of the newest)
static int g_serving;  // TRAINER_GEN of the state that gets pipe lines and ticks (0: none yet)
static bool g_hello;   // a synthetic "connected" is owed to the newly served state
static bool g_client;  // a pipe client is connected, as seen by the game thread
static thread_local std::string g_lastError; // per thread: frames can run on several threads
static thread_local bool t_busy;

static std::string Utf8(const std::wstring& w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

static std::wstring Wide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), w.data(), n);
    return w;
}

void Log(const std::string& line)
{
    static std::mutex lock;
    std::lock_guard<std::mutex> g(lock);
    std::ofstream f(g_dir + L"bridge.log", std::ios::app | std::ios::binary);
    SYSTEMTIME t; GetLocalTime(&t);
    char ts[32];
    sprintf_s(ts, "%04d-%02d-%02d %02d:%02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    f << ts << line << "\r\n";
}

// MH_ERROR_MEMORY_ALLOC means no executable block could be allocated within MinHook's range of the target (TWW3,
// 2026-11-28): log why, so the cause (address space full vs. executable memory refused) can be told apart.
static void LogAllocProbe(void* target)
{
    void* any = VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    DWORD anyErr = any ? 0 : GetLastError();
    if (any) VirtualFree(any, 0, MEM_RELEASE);
    SYSTEM_INFO si; GetSystemInfo(&si);
    auto t = reinterpret_cast<ULONG_PTR>(target);
    ULONG_PTR lo = t > 0x7FF00000 ? t - 0x7FF00000 : reinterpret_cast<ULONG_PTR>(si.lpMinimumApplicationAddress), hi = t + 0x7FF00000;
    size_t freeRegions = 0, freeMB = 0, tried = 0, failed = 0; DWORD lastErr = 0;
    MEMORY_BASIC_INFORMATION mbi;
    for (ULONG_PTR a = lo; a < hi && VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof mbi); a = reinterpret_cast<ULONG_PTR>(mbi.BaseAddress) + mbi.RegionSize)
    {
        if (mbi.State != MEM_FREE) continue;
        ULONG_PTR start = (reinterpret_cast<ULONG_PTR>(mbi.BaseAddress) + si.dwAllocationGranularity - 1) / si.dwAllocationGranularity * si.dwAllocationGranularity;
        if (start + 0x1000 > reinterpret_cast<ULONG_PTR>(mbi.BaseAddress) + mbi.RegionSize) continue;
        freeRegions++; freeMB += mbi.RegionSize >> 20;
        if (tried < 3)
        {
            tried++;
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(start), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) VirtualFree(p, 0, MEM_RELEASE);
            else { failed++; lastErr = GetLastError(); }
        }
    }
    char b[300];
    sprintf_s(b, "alloc probe: target %p, RWX anywhere %s (err %lu), free regions within 2 GB: %zu (%zu MB), RWX near: %zu of %zu failed (err %lu)",
        target, any ? "ok" : "refused", anyErr, freeRegions, freeMB, failed, tried, lastErr);
    Log(b);
}

// ---- Lua side ----

// Returns false when the call raised.
static bool Protected(lua_State* L, int nargs, const char* what)
{
    if (api.PCall(L, nargs, 0) == 0) return true;
    std::string msg = std::string(what) + ": " + api.ToString(L, -1);
    if (msg != g_lastError) Log(msg); // an error every frame is logged once until it changes
    g_lastError = msg;
    return false;
}

// Pushes the loaded chunk, or an error message and returns non-zero. Its C++ objects are gone before the caller raises.
static int LoadFile(lua_State* L, const char* path)
{
    std::ifstream f(Wide(path), std::ios::binary);
    if (!f) { api.pushstring(L, ("cannot open " + std::string(path)).c_str()); return 1; }
    std::stringstream ss; ss << f.rdbuf();
    std::string src = ss.str();
    return api.LoadBuffer(L, src.data(), src.size(), ("@" + std::string(path)).c_str());
}

static int __cdecl L_dofile(lua_State* L)
{
    const char* path = api.tolstring(L, 1, nullptr);
    if (!path) { api.pushstring(L, "trainer_dofile: path expected"); return api.error(L); }
    int base = api.gettop(L);
    if (LoadFile(L, path)) return api.error(L);
    api.Call(L, 0, LUA_MULTRET);
    return api.gettop(L) - base;
}

static int __cdecl L_send(lua_State* L)
{
    size_t n = 0;
    if (const char* s = api.tolstring(L, 1, &n)) PipeSend(s, n);
    return 0;
}

static int __cdecl L_log(lua_State* L)
{
    if (const char* s = api.tolstring(L, 1, nullptr)) Log(std::string("lua: ") + s);
    return 0;
}

static int __cdecl L_keydown(lua_State* L)
{
    const char* s = api.tolstring(L, 1, nullptr);
    api.pushboolean(L, s && KeyDown(s));
    return 1;
}

// trainer_ready() (set by init.lua) says whether the state's host has started; a state without one counts as ready,
// unless its init.lua raised at top level (TRAINER_BROKEN): served, it would eat pipe lines with no host to take them.
// A string ("refused": the adapter refused to start) is Refused: served only while no state is, to tell the app why.
enum { NotReady, Ready_, Refused };
static int Ready(lua_State* L, int top)
{
    api.GetGlobal(L, "TRAINER_BROKEN");
    bool broken = api.type(L, -1) != LUA_TNIL;
    api.settop(L, top);
    if (broken) return NotReady;
    api.GetGlobal(L, "trainer_ready");
    int ready = api.type(L, -1) != LUA_TFUNCTION ? Ready_ : NotReady;
    if (!ready)
    {
        if (api.PCall(L, 0, 1) == 0) ready = api.type(L, -1) == LUA_TSTRING ? Refused : api.toboolean(L, -1) != 0 ? Ready_ : NotReady;
        else { std::string msg = std::string("trainer_ready: ") + api.ToString(L, -1); if (msg != g_lastError) Log(msg); g_lastError = msg; }
    }
    api.settop(L, top);
    return ready;
}

// One frame at a time: a game calling a hooked export on a second thread (lua_gc) must not run the trainer's Lua or
// touch g_gen and g_serving at the same time as the main thread. A call that finds a frame running just passes through.
static volatile LONG g_inFrame;
struct OneFrame
{
    bool mine = InterlockedCompareExchange(&g_inFrame, 1, 0) == 0;
    ~OneFrame() { if (mine) InterlockedExchange(&g_inFrame, 0); }
};

static void Frame(lua_State* L)
{
    OneFrame one;
    if (!one.mine) return;
    if (!api.checkstack(L, 8)) return; // the frame pushes up to 4 values; no room (deep recursion): skip this frame
    int top = api.gettop(L);
    // A state without the TRAINER global is new: the first one, or one the game made after closing the last (Hades
    // rebuilds its Lua state on every save load; TWW3 makes one script environment per frontend, campaign and battle).
    // Each gets the globals and init.lua once; an init error is logged and not retried in that state. TRAINER_GEN numbers
    // the states in the order they were set up.
    api.GetGlobal(L, "TRAINER");
    bool fresh = api.type(L, -1) == LUA_TNIL;
    api.settop(L, top);
    if (fresh)
    {
        if (g_gen) Log("new Lua state, running init.lua again");
        api.pushboolean(L, 1); api.SetGlobal(L, "TRAINER");
        api.pushstring(L, std::to_string(++g_gen).c_str()); api.SetGlobal(L, "TRAINER_GEN");
        api.pushstring(L, Utf8(g_dir).c_str()); api.SetGlobal(L, "TRAINER_DIR");
        api.pushcclosure(L, L_send, 0); api.SetGlobal(L, "trainer_send");
        api.pushcclosure(L, L_dofile, 0); api.SetGlobal(L, "trainer_dofile");
        api.pushcclosure(L, L_keydown, 0); api.SetGlobal(L, "trainer_keydown");
        api.pushcclosure(L, L_log, 0); api.SetGlobal(L, "trainer_log");
        api.GetGlobal(L, "trainer_dofile");
        api.pushstring(L, Utf8(g_dir + L"lua\\init.lua").c_str());
        if (!Protected(L, 1, "init.lua")) { api.pushboolean(L, 1); api.SetGlobal(L, "TRAINER_BROKEN"); }
        api.settop(L, top);
    }
    // Pipe lines and ticks go to one state: the newest whose host has started. Until one has, lines wait in the pipe
    // queue; an older state the game keeps running beside a newer one (or one that never starts a host) gets neither.
    api.GetGlobal(L, "TRAINER_GEN");
    const char* g = api.tolstring(L, -1, nullptr);
    int gen = g ? atoi(g) : 0;
    api.settop(L, top);
    if (gen < g_serving) return;
    if (gen > g_serving)
    {
        int ready = Ready(L, top);
        if (ready == NotReady || (ready == Refused && g_serving)) return;
        if (g_serving) Log("serving Lua state " + std::to_string(gen));
        g_serving = gen;
        // The client's "connected" went to the old state's host: tell the new one, so it sends a fresh hello.
        g_hello = g_client;
    }
    std::vector<std::string> lines;
    PipeTake(lines);
    if (g_hello) lines.insert(lines.begin(), "{\"Type\":\"connected\"}");
    g_hello = false;
    for (auto& line : lines)
    {
        if (line == "{\"Type\":\"connected\"}") g_client = true;
        else if (line == "{\"Type\":\"disconnected\"}") g_client = false;
        api.GetGlobal(L, "trainer_recv");
        if (api.type(L, -1) == LUA_TFUNCTION) { api.pushstring(L, line.c_str()); Protected(L, 1, "trainer_recv"); }
        api.settop(L, top);
    }
    api.GetGlobal(L, "trainer_tick");
    if (api.type(L, -1) == LUA_TFUNCTION) Protected(L, 0, "trainer_tick");
    api.settop(L, top);
}

// ---- hooks: only the outermost call on a thread is a frame; nested ones (and the bridge's own pcalls) pass through ----

struct Busy { Busy() { t_busy = true; } ~Busy() { t_busy = false; } };

// bridge.txt line 4 "fenv:<name>" (Lua 5.1; TWW3 "fenv:core"): the game's scripts live in an environment of their own and
// the thread that calls them has another globals table, without the game's objects. Seen in TWW3 2026-11-30: after a
// campaign load the calling threads' tables never get `core`, so the adapter waited forever and the app kept the main
// menu's rows. When the function about to be called is a Lua function whose environment holds <name> (raw), that
// environment stands in as the thread's globals table for the frame (init.lua's getfenv(0) and every global the bridge
// reads or writes), and the thread's own table comes back before the game's call runs.
static std::string g_fenvKey;

static void FrameInCalleeEnv(lua_State* L, int nargs)
{
    int top = api.gettop(L), fn = top - nargs;
    if (g_fenvKey.empty() || fn < 1 || api.type(L, fn) != LUA_TFUNCTION || !api.checkstack(L, 12)) { Frame(L); return; }
    api.getfenv(L, fn);                               // env (a C function gives the thread's table or its own)
    bool has = false;
    if (api.type(L, -1) == 5 /* LUA_TTABLE */) { api.pushstring(L, g_fenvKey.c_str()); api.rawget(L, -2); has = api.type(L, -1) != LUA_TNIL; api.settop(L, top + 1); }
    if (!has) { api.settop(L, top); Frame(L); return; }
    api.pushvalue(L, LUA51_GLOBALSINDEX);             // env, the thread's own table
    api.pushvalue(L, -2);
    api.replace(L, LUA51_GLOBALSINDEX);               // the callee's environment is the globals table for the frame
    Frame(L);
    api.settop(L, top + 2);
    api.replace(L, LUA51_GLOBALSINDEX);               // the thread's own table again
    api.settop(L, top);
}

static int (__cdecl* g_pcall)(lua_State*, int, int, int);
static int __cdecl HookPcall(lua_State* L, int nargs, int nres, int errfunc)
{
    if (t_busy) return g_pcall(L, nargs, nres, errfunc);
    Busy b;
    FrameInCalleeEnv(L, nargs);
    return g_pcall(L, nargs, nres, errfunc);
}

static int (__cdecl* g_pcallk)(lua_State*, int, int, int, intptr_t, void*);
static int __cdecl HookPcallK(lua_State* L, int nargs, int nres, int errfunc, intptr_t ctx, void* k)
{
    if (t_busy) return g_pcallk(L, nargs, nres, errfunc, ctx, k);
    Busy b;
    Frame(L);
    return g_pcallk(L, nargs, nres, errfunc, ctx, k);
}

// lua_gc (5.1-5.3: int lua_gc(lua_State*, int what, int data)) for a game that calls no Lua function per frame (Isaac
// without mods calls only lua_gc on each room load): the frame runs before the collection. Busy also covers the original
// call, so a lua_gc made inside a hooked call (collectgarbage in a callback, our own frame) never starts a frame.
static int (__cdecl* g_gc)(lua_State*, int, int);
static int __cdecl HookGc(lua_State* L, int what, int data)
{
    if (t_busy) return g_gc(L, what, data);
    Busy b;
    Frame(L);
    return g_gc(L, what, data);
}

static int Init(const char* pipeName)
{
    std::ifstream f(g_dir + L"bridge.txt");
    std::string module, version, hook, extra;
    std::getline(f, module); std::getline(f, version); std::getline(f, hook); std::getline(f, extra);
    for (auto* s : { &module, &version, &hook, &extra }) while (!s->empty() && (s->back() == '\r' || s->back() == ' ')) s->pop_back();
    if (module.size() >= 3 && (unsigned char)module[0] == 0xEF) module.erase(0, 3); // UTF-8 BOM
    int ver = version == "5.1" ? 51 : version == "5.2" ? 52 : version == "5.3" ? 53 : 0;
    if (!ver || hook.empty()) { Log("bridge.txt: expected module, version (5.1/5.2/5.3), export"); return 2; }

    // "pdb:<module>": Lua is linked into the game's module, so its functions come from the module's own PDB.
    bool pdbMode = module.rfind("pdb:", 0) == 0;
    if (pdbMode) module.erase(0, 4);
    HMODULE mod = GetModuleHandleW(Wide(module).c_str());
    if (!mod) { Log("module not loaded: " + module); return 2; }
    PdbSymbols pdb; // freed when Init returns; the addresses stay valid (the module stays loaded)
    if (pdbMode)
    {
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(mod, path, MAX_PATH);
        std::string err = pdb.Open(path, (DWORD64)(uintptr_t)mod);
        if (!err.empty()) { Log("pdb of " + module + ": " + err); return 2; }
    }
    std::function<void*(const char*)> find = [&](const char* n) { return pdbMode ? pdb.Find(n) : (void*)GetProcAddress(mod, n); };
    const char* what = pdbMode ? "symbol " : "export ";
    std::string missing = api.Resolve(find, ver);
    if (!missing.empty()) { Log("missing " + std::string(what) + missing + " in " + module); return 2; }
    if (extra.rfind("fenv:", 0) == 0 && ver == 51)
    {
        *(void**)&api.getfenv = find("lua_getfenv");
        *(void**)&api.replace = find("lua_replace");
        if (api.getfenv && api.replace) g_fenvKey = extra.substr(5);
        else Log("bridge.txt fenv: lua_getfenv or lua_replace not found in " + module + "; the thread's globals are used");
    }
    // REPENTOGON's Repentogon\Lua5.3.3r.dll is Lua 5.4.6 with every 5.3 name too (dumpbin /exports); 5.4 alone exports
    // lua_newuserdatauv. Refuse before any hook: 5.4's lua_gc is variadic and its state layout differs.
    if (ver != 51 && find("lua_newuserdatauv")) { Log("refused: REPENTOGON (Lua 5.4) is loaded in " + module + "; start without REPENTOGON"); return 2; }

    // Line 3 names one export or several, comma-separated (Isaac: "lua_pcallk,lua_gc"); each gets the same frame logic.
    struct Target { std::string name; void* target; void* detour; void** orig; };
    std::vector<Target> targets;
    std::stringstream names(hook);
    for (std::string name; std::getline(names, name, ',');)
    {
        while (!name.empty() && name.front() == ' ') name.erase(0, 1);
        while (!name.empty() && name.back() == ' ') name.pop_back();
        Target t{ name, nullptr, nullptr, nullptr };
        if (name == "lua_pcall" && ver == 51) { t.detour = (void*)HookPcall; t.orig = (void**)&g_pcall; }
        else if (name == "lua_pcallk" && ver != 51) { t.detour = (void*)HookPcallK; t.orig = (void**)&g_pcallk; }
        else if (name == "lua_gc") { t.detour = (void*)HookGc; t.orig = (void**)&g_gc; }
        else { Log("unsupported hook " + name + " for Lua " + version); return 2; }
        for (auto& o : targets) if (o.orig == t.orig) { Log("hook named twice: " + name); return 2; }
        if (!(t.target = find(name.c_str()))) { Log("missing " + std::string(what) + name + " in " + module); return 2; }
        targets.push_back(t);
    }

    MH_STATUS st = MH_Initialize();
    if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) { Log(std::string("MH_Initialize ") + MH_StatusToString(st)); return 2; }
    auto unhook = [&]() { for (auto& t : targets) MH_RemoveHook(t.target); AbsHookRemoveAll(); };
    for (auto& t : targets)
        if ((st = MH_CreateHook(t.target, t.detour, t.orig)) != MH_OK || (st = MH_EnableHook(t.target)) != MH_OK)
        {
            Log("hook " + t.name + ": " + MH_StatusToString(st));
            if (st == MH_ERROR_MEMORY_ALLOC)
            {
                LogAllocProbe(t.target);
                MH_RemoveHook(t.target);
                std::string why = AbsHookCreate(t.target, t.detour, t.orig);
                if (why.empty()) { Log("hook " + t.name + ": absolute jump instead (no free memory within 2 GB)"); continue; }
                Log("hook " + t.name + ": absolute jump refused: " + why);
            }
            unhook();
            return 2;
        }
    if (!PipeStart(pipeName)) { Log("pipe thread failed"); unhook(); return 2; }
    Log("hooked " + hook + " in " + module + (pdbMode ? " (pdb, Lua " : " (Lua ") + version + "), pipe " + pipeName);
    return 0;
}

extern "C" __declspec(dllexport) int __cdecl Start(const char* pipeName)
{
    if (InterlockedExchange(&g_started, 1)) return 1;
    int r = Init(pipeName);
    if (r) InterlockedExchange(&g_started, 0); // a failed start can be retried
    return r;
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        wchar_t buf[MAX_PATH];
        GetModuleFileNameW(mod, buf, MAX_PATH);
        g_dir = buf;
        g_dir.erase(g_dir.find_last_of(L"\\/") + 1);
    }
    return TRUE;
}
