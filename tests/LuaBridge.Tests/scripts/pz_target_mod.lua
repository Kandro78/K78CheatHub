-- LuaTarget script: pz_target.lua with the PZ Cheat Menu mod itself loaded.
PZ_MOD = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "pz_target.lua")
