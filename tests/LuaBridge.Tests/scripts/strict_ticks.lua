-- Bridge init.lua under a strict _G: defines only trainer_tick (raw, as plain assignment would raise); trainer_recv stays undefined.
local n = 0
rawset(_G, "trainer_tick", function()
  n = n + 1
  trainer_log("tick " .. n)
end)
