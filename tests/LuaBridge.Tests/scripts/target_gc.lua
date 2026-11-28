-- LuaTarget script: a game that never calls Lua per frame (Isaac without mods): LuaTarget calls only lua_gc each frame.
gc_only = true
function frame() error("frame() must not be called in a gc-only target") end
