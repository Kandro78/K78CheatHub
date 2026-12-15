-- LuaTarget script: campaign script environment after returning from battle (_G._k78_tww3_settings already populated).
_G._k78_tww3_settings = { cb_gdp = -25, ct_fast_build = true }
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "tww3_target.lua")
