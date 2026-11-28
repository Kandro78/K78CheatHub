-- LuaTarget script: isaac_target.lua with "Lua is resetting!": LuaTarget replaces the state every 40 frames. The new
-- state's first hooked call is the one that runs this script, so the bridge's frame (and init.lua) comes before any of
-- the game's globals (ModCallbacks, CallbackPriority, Isaac.AddPriorityCallback) exist, as for enums.lua in the game.
ISAAC_RESET_AT = 40
dofile((debug.getinfo(1, "S").source:sub(2):gsub("[^\\/]+$", "")) .. "isaac_target.lua")
