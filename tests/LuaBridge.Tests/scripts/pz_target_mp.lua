-- LuaTarget script: pz_target.lua on a multiplayer client (isClient() true).
PZ_MP = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "pz_target.lua")
