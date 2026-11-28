-- LuaTarget script: hades_target.lua with the Cheat Menu installed through ModImporter (its globals load with the game's).
HADES_MOD_ON = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "hades_target.lua")
