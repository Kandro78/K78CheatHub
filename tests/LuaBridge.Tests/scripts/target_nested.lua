-- LuaTarget script: frame() runs a pcall inside itself (in 5.2/5.3 Lua's pcall goes through lua_pcallk again).
function frame() pcall(function() end) end
