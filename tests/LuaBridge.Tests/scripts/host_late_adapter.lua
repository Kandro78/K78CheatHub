-- Stub adapter that fails to load until the target has run for a while (a game whose scripts define what the adapter
-- needs at file load only after the trainer's first frame): init.lua must retry, not leave a state that counts as ready.
if not rawget(getfenv and getfenv(0) or _G, "late_global") then error("late_global not there yet") end
return trainer_dofile(TRAINER_DIR .. "lua\\stub_hello.lua")
