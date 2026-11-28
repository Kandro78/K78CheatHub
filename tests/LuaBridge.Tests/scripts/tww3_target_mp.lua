-- LuaTarget script: tww3_target.lua in a multiplayer campaign (cm:is_multiplayer() true).
TWW3_MP = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "tww3_target.lua")
