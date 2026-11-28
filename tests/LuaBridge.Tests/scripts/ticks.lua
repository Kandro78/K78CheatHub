-- Bridge init.lua: counts ticks; raises on the tick named in the global FAIL_AT (if any).
local n = 0
function trainer_tick()
  n = n + 1
  trainer_log("tick " .. n)
  if n == FAIL_AT then error("boom at " .. n) end
end
