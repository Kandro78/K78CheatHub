-- hades2_target.lua with the Hades II Cheat Menu already loaded by Hell2Modding (its game-side handler exists).
CheatMenu_PressItem = function() end
local dir = debug.getinfo(1, "S").source:match("^@(.*[\\/])")
dofile(dir .. "hades2_target.lua")
