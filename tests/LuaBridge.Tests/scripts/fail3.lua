-- Bridge init.lua: ticks.lua with an error on tick 3 (loaded through trainer_dofile).
FAIL_AT = 3
trainer_dofile(TRAINER_DIR .. "lua\\ticks.lua")
