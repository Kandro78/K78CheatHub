-- LuaTarget script: pz_target.lua in the main menu (getPlayer() nil).
PZ_MENU = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "pz_target.lua")
