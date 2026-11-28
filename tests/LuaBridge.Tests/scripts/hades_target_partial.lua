-- LuaTarget script: a Hades state whose scripts never finish loading (SaveIgnores exists, GetRarityChances never comes),
-- so the adapter's ready() stays false. The trainer's globals must still go into SaveIgnores. Prints what the test reads.
SaveIgnores = { SaveIgnores = true }
local said
function frame()
  if not said and SaveIgnores.TRAINER and SaveIgnores.TRAINER_GEN and SaveIgnores.TRAINER_DIR then
    said = true
    print("ignored")
  end
end
