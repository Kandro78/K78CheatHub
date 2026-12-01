// The slice of the Lua C API the bridge uses, resolved by name from the game's Lua module (5.1, 5.2 or 5.3).
// Constants and signatures checked against lua.h / lauxlib.h of lua-5.1.5, 5.2.4 and 5.3.3 (lua.org/ftp).
#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

typedef struct lua_State lua_State;
typedef int (__cdecl* lua_CFunction)(lua_State*);

constexpr int LUA_MULTRET = -1;
constexpr int LUA51_GLOBALSINDEX = -10002;     // 5.1 lua.h:38
constexpr int LUA52_REGISTRYINDEX = -1001000;  // 5.2/5.3: -LUAI_MAXSTACK - 1000, LUAI_MAXSTACK 1000000
constexpr int LUA52_RIDX_GLOBALS = 2;
constexpr int LUA_TNIL = 0;
constexpr int LUA_TSTRING = 4;
constexpr int LUA_TFUNCTION = 6;

struct LuaApi
{
    int version = 0; // 51, 52, 53
    int (__cdecl* gettop)(lua_State*) = nullptr;
    void (__cdecl* settop)(lua_State*, int) = nullptr;
    int (__cdecl* type)(lua_State*, int) = nullptr;
    const char* (__cdecl* tolstring)(lua_State*, int, size_t*) = nullptr;
    void (__cdecl* pushboolean)(lua_State*, int) = nullptr;
    const char* (__cdecl* pushstring)(lua_State*, const char*) = nullptr; // 5.1 returns void; the result is never used
    void (__cdecl* pushcclosure)(lua_State*, lua_CFunction, int) = nullptr;
    int (__cdecl* error)(lua_State*) = nullptr;
    int (__cdecl* toboolean)(lua_State*, int) = nullptr;
    void (__cdecl* pushvalue)(lua_State*, int) = nullptr;
    void (__cdecl* rawget)(lua_State*, int) = nullptr; // 5.3 returns the type; unused
    void (__cdecl* rawset)(lua_State*, int) = nullptr;
    int (__cdecl* checkstack)(lua_State*, int) = nullptr;
    // 5.1
    int (__cdecl* pcall51)(lua_State*, int, int, int) = nullptr;
    void (__cdecl* call51)(lua_State*, int, int) = nullptr;
    int (__cdecl* loadbuffer51)(lua_State*, const char*, size_t, const char*) = nullptr;
    // 5.1, only for bridge.txt's "fenv:<name>" line (resolved in Init; null otherwise)
    void (__cdecl* getfenv)(lua_State*, int) = nullptr;
    void (__cdecl* replace)(lua_State*, int) = nullptr;
    // 5.2/5.3 (ctx is int in 5.2, intptr_t in 5.3: same register/slot for the values passed here)
    // n is int in 5.2 and lua_Integer in 5.3 (64-bit unless LUA_32BITS); a 64-bit argument fits both: same register on
    // x64, and on x86 (cdecl, caller pops) the low dword sits where an int parameter would.
    void (__cdecl* rawgeti)(lua_State*, int, long long) = nullptr;
    int (__cdecl* pcallk)(lua_State*, int, int, int, intptr_t, void*) = nullptr;
    void (__cdecl* callk)(lua_State*, int, int, intptr_t, void*) = nullptr;
    int (__cdecl* loadbufferx)(lua_State*, const char*, size_t, const char*, const char*) = nullptr;

    // Fills the pointers through `find` (an export lookup, or the PDB's symbols for a Lua linked into the game);
    // returns the first missing name, or "" when all were found.
    std::string Resolve(const std::function<void*(const char*)>& find, int ver)
    {
        version = ver;
#define GET(field, name) if (!(*(void**)&field = find(name))) return name;
        GET(gettop, "lua_gettop") GET(settop, "lua_settop") GET(type, "lua_type") GET(tolstring, "lua_tolstring")
        GET(pushboolean, "lua_pushboolean") GET(pushstring, "lua_pushstring") GET(pushcclosure, "lua_pushcclosure")
        GET(error, "lua_error") GET(toboolean, "lua_toboolean") GET(pushvalue, "lua_pushvalue") GET(rawget, "lua_rawget") GET(rawset, "lua_rawset")
        GET(checkstack, "lua_checkstack")
        if (ver == 51)
        {
            GET(pcall51, "lua_pcall") GET(call51, "lua_call")
            GET(loadbuffer51, "luaL_loadbuffer")
        }
        else
        {
            GET(rawgeti, "lua_rawgeti") GET(pcallk, "lua_pcallk") GET(callk, "lua_callk")
            GET(loadbufferx, "luaL_loadbufferx")
        }
#undef GET
        return "";
    }

    // Globals are read and written raw: a game's _G metatable (strict.lua, sandboxes) could raise outside any pcall.
    void PushGlobals(lua_State* L) { if (version == 51) pushvalue(L, LUA51_GLOBALSINDEX); else rawgeti(L, LUA52_REGISTRYINDEX, LUA52_RIDX_GLOBALS); }
    // Pushes the globals table, then the value (the caller restores the top).
    void GetGlobal(lua_State* L, const char* n) { PushGlobals(L); pushstring(L, n); rawget(L, -2); }
    // Pops the value on top into _G[n].
    void SetGlobal(lua_State* L, const char* n) { PushGlobals(L); pushstring(L, n); pushvalue(L, -3); rawset(L, -3); settop(L, -3); }
    int PCall(lua_State* L, int nargs, int nres) { return version == 51 ? pcall51(L, nargs, nres, 0) : pcallk(L, nargs, nres, 0, 0, nullptr); }
    void Call(lua_State* L, int nargs, int nres) { if (version == 51) call51(L, nargs, nres); else callk(L, nargs, nres, 0, nullptr); }
    int LoadBuffer(lua_State* L, const char* s, size_t n, const char* name)
    {
        return version == 51 ? loadbuffer51(L, s, n, name) : loadbufferx(L, s, n, name, nullptr);
    }
    const char* ToString(lua_State* L, int i) { const char* s = tolstring(L, i, nullptr); return s ? s : "(not a string)"; }
};
