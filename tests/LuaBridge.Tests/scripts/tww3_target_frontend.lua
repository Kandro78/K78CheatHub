-- LuaTarget script: tww3_target.lua on the frontend (core:is_frontend() true, cm nil).
TWW3_FRONTEND = true
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "tww3_target.lua")
