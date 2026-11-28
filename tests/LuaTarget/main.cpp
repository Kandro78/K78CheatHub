// Offline stand-in for a Lua game: LuaTarget.exe <lua dll> <script> <frames> [delayMs]
// When the script sets the global reset_state, the state is closed and a new one runs the script again (as Hades).
// Loads the game's Lua DLL, runs <script> in a new state, prints "ready" and waits for a line on stdin (the test injects
// the bridge meanwhile), waits delayMs, then calls the global frame() through lua_pcall / lua_pcallk (the hooked export)
// every 16 ms, printing "frame <n> <top before> <top after>", and exits after <frames>. When the script sets gc_only, it
// calls only lua_gc(L, LUA_GCCOUNT, 0) instead (Isaac without mods: the engine's lua_gc on room loads), printing "gc <n>".
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

typedef struct lua_State lua_State;

int wmain(int argc, wchar_t** argv)
{
    if (argc < 4) { printf("usage: LuaTarget.exe <lua dll> <script> <frames> [delayMs]\n"); return 1; }
    HMODULE lua = LoadLibraryExW(argv[1], nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!lua) { printf("LoadLibrary error %lu\n", GetLastError()); return 1; }
    int frames = _wtoi(argv[3]), delay = argc > 4 ? _wtoi(argv[4]) : 0;

    auto newstate = (lua_State*(__cdecl*)())GetProcAddress(lua, "luaL_newstate");
    auto openlibs = (void(__cdecl*)(lua_State*))GetProcAddress(lua, "luaL_openlibs");
    auto gettop = (int(__cdecl*)(lua_State*))GetProcAddress(lua, "lua_gettop");
    auto settop = (void(__cdecl*)(lua_State*, int))GetProcAddress(lua, "lua_settop");
    auto tolstring = (const char*(__cdecl*)(lua_State*, int, size_t*))GetProcAddress(lua, "lua_tolstring");
    auto getfield = (void(__cdecl*)(lua_State*, int, const char*))GetProcAddress(lua, "lua_getfield");
    auto getglobal = (void(__cdecl*)(lua_State*, const char*))GetProcAddress(lua, "lua_getglobal"); // 5.2/5.3 only
    auto pcallk = (int(__cdecl*)(lua_State*, int, int, int, intptr_t, void*))GetProcAddress(lua, "lua_pcallk");
    auto pcall = (int(__cdecl*)(lua_State*, int, int, int))GetProcAddress(lua, "lua_pcall"); // 5.1
    auto loadfilex = (int(__cdecl*)(lua_State*, const char*, const char*))GetProcAddress(lua, "luaL_loadfilex");
    auto loadfile = (int(__cdecl*)(lua_State*, const char*))GetProcAddress(lua, "luaL_loadfile");
    if (!newstate || !openlibs || !gettop || !settop || !tolstring || !getfield || !(pcallk || pcall) || !(loadfilex || loadfile))
    { printf("missing Lua exports\n"); return 1; }

    auto close = (void(__cdecl*)(lua_State*))GetProcAddress(lua, "lua_close");
    auto toboolean = (int(__cdecl*)(lua_State*, int))GetProcAddress(lua, "lua_toboolean");
    auto pushstring = (const char*(__cdecl*)(lua_State*, const char*))GetProcAddress(lua, "lua_pushstring");
    auto pushvalue = (void(__cdecl*)(lua_State*, int))GetProcAddress(lua, "lua_pushvalue");
    auto rawget = (void(__cdecl*)(lua_State*, int))GetProcAddress(lua, "lua_rawget");
    auto rawgeti = (void(__cdecl*)(lua_State*, int, long long))GetProcAddress(lua, "lua_rawgeti"); // 5.2/5.3; 64-bit n fits both
    auto gc = (int(__cdecl*)(lua_State*, int, int))GetProcAddress(lua, "lua_gc");
    if (!toboolean || !pushstring || !pushvalue || !rawget || !gc) { printf("missing Lua exports\n"); return 1; }
    auto call = [&](lua_State* L) { return pcallk ? pcallk(L, 0, 0, 0, 0, nullptr) : pcall(L, 0, 0, 0); };
    auto get = [&](lua_State* L, const char* n) { if (getglobal) getglobal(L, n); else getfield(L, -10002, n); }; // 5.1 LUA_GLOBALSINDEX
    char script[MAX_PATH * 3];
    WideCharToMultiByte(CP_ACP, 0, argv[2], -1, script, sizeof script, nullptr, nullptr);
    // A new state running the script (through the hooked call once the bridge is in, as a game loading its scripts).
    auto open = [&]() -> lua_State* {
        lua_State* L = newstate();
        openlibs(L);
        if ((loadfilex ? loadfilex(L, script, nullptr) : loadfile(L, script)) || call(L)) { printf("script error %s\n", tolstring(L, -1, nullptr)); exit(1); }
        return L;
    };
    lua_State* L = open();
    // A script that sets two_states gets a second state running it too, called after the first each frame (a game with
    // two script environments alive at once, such as an old one next to a new one).
    lua_State* L2 = nullptr;
    if (pcallk && rawgeti) rawgeti(L, -1001000, 2); else pushvalue(L, -10002); // raw: strict-globals scripts raise on reads
    pushstring(L, "two_states");
    rawget(L, -2);
    if (toboolean(L, -1)) L2 = open();
    settop(L, 0);
    if (pcallk && rawgeti) rawgeti(L, -1001000, 2); else pushvalue(L, -10002);
    pushstring(L, "gc_only");
    rawget(L, -2);
    bool gcOnly = toboolean(L, -1) != 0;
    settop(L, 0);

    printf("ready\n"); fflush(stdout);
    std::string go;
    std::getline(std::cin, go);
    Sleep(delay);
    for (int i = 1; i <= frames; i++)
    {
        if (gcOnly)
        {
            int top = gettop(L);
            gc(L, 3, 0); // LUA_GCCOUNT in 5.1, 5.2 and 5.3
            printf("gc %d %d %d\n", i, top, gettop(L)); fflush(stdout);
            Sleep(16);
            continue;
        }
        int before = gettop(L);
        get(L, "frame");
        if (call(L)) { printf("frame error %s\n", tolstring(L, -1, nullptr)); settop(L, before); }
        printf("frame %d %d %d\n", i, before, gettop(L)); fflush(stdout);
        // The script sets reset_state to have the state replaced, as Hades does on every save load.
        // Read raw: the strict-globals test scripts raise on reading an undefined global.
        if (pcallk && rawgeti) rawgeti(L, -1001000, 2); else pushvalue(L, -10002); // 5.2/5.3 registry globals, 5.1 LUA_GLOBALSINDEX
        pushstring(L, "reset_state");
        rawget(L, -2);
        bool reset = close && toboolean(L, -1);
        settop(L, before);
        if (reset) { close(L); L = open(); printf("state reset\n"); fflush(stdout); }
        if (L2)
        {
            int top2 = gettop(L2);
            get(L2, "frame");
            if (call(L2)) printf("frame2 error %s\n", tolstring(L2, -1, nullptr));
            settop(L2, top2);
        }
        Sleep(16);
    }
    return 0;
}
