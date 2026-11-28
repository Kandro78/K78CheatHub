-- LuaTarget script: asks LuaTarget to replace the Lua state after 20 frames (close, new state, script again), as Hades
-- does on every save load. Each new state counts from 0 again, so it repeats every 20 frames.
local frames = 0
function frame()
  frames = frames + 1
  if frames == 20 then reset_state = true end
end
