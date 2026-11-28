-- LuaTarget script: tww3_target.lua with the Cheat Menu pack on (the game's mod loader has run its main file).
TWW3_PACK_ON = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "tww3_target.lua")
