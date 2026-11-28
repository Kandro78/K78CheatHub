-- LuaTarget script: sets the global late_global on its 10th frame.
local frames = 0
function frame()
  frames = frames + 1
  if frames == 10 then late_global = true end
end
