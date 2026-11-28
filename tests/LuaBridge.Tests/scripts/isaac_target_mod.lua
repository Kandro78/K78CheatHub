-- LuaTarget script: isaac_target.lua with the Cheat Menu mod enabled in the game (its global is there before the trainer).
ISAAC_MOD_ON = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "isaac_target.lua")
