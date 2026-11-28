-- LuaTarget script: pz_target.lua in a save with the menu's ModData, God Mode stored on.
PZ_STORED = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "pz_target.lua")
