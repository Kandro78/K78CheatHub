-- Hades adapter: runs the Hades Cheat Menu's own main.lua (lua\mod\, copied from the mod's repo at build time) and turns
-- the rows of its six tabs (CheatMenu_BuildCategories) into app rows. The game rebuilds its Lua state on every save load
-- and on the way back to the House; the bridge then runs init.lua again and this adapter starts over in the new state.
local MOD = TRAINER_DIR .. "lua\\mod\\"

-- Globals the trainer creates. The game saves every non-function global outside SaveIgnores (Main.lua Save, luabins):
-- TRAINER_HOST holds functions, so without this the game's save would fail.
local OURS = { "TRAINER", "TRAINER_GEN", "TRAINER_DIR", "TRAINER_HOST", "trainer_send", "trainer_dofile", "trainer_keydown",
  "trainer_log", "trainer_recv", "trainer_tick", "trainer_ready" }

-- What the mod's code needs at load (its wrappers skip a missing function for good) and when building its rows.
-- RoomManager.lua, which the mod is normally imported at the end of, defines GetRarityChances; a script file runs in one
-- call, so once these exist the game's scripts are loaded.
local NEEDS = { "SaveIgnores", "LootData", "ScreenData", "ResourceData", "WeaponSets", "Damage",
  "CalculateDamageMultipliers", "GetRarityChances", "GetEligibleLootNames", "BeginOpeningCodex", "OnControlPressed" }

local rows = trainer_dofile(TRAINER_DIR .. "lua\\rows.lua")

-- The mod's InRun (a local there): in an escape attempt, not in the House.
local function in_run()
  return CurrentRun ~= nil and CurrentRun.Hero ~= nil and CurrentRun.Hero.ObjectId ~= nil and not CurrentRun.Hero.IsDead
    and CurrentRun.CurrentRoom ~= nil and CurrentDeathAreaRoom == nil
end

-- Loads main.lua without its R + C screen: with BeginOpeningCodex absent its Wrap skips it, and OnControlPressed binds nothing.
local function load_mod()
  local codex, control = rawget(_G, "BeginOpeningCodex"), rawget(_G, "OnControlPressed")
  rawset(_G, "BeginOpeningCodex", nil)
  rawset(_G, "OnControlPressed", function() end)
  local ok, err = pcall(trainer_dofile, MOD .. "main.lua")
  rawset(_G, "BeginOpeningCodex", codex)
  rawset(_G, "OnControlPressed", control)
  if not ok then error(err, 0) end
end

local game = { name = "Hades", rows = {} }

function game.ready()
  -- Before the NEEDS check: the game can save while ready() is still false, and a saved TRAINER_GEN would come back on load.
  local ignores = rawget(_G, "SaveIgnores")
  if ignores then for _, n in ipairs(OURS) do ignores[n] = true end end
  for _, n in ipairs(NEEDS) do if rawget(_G, n) == nil then return false end end
  -- ModImporter put the mod into the game's scripts: a second copy would wrap Damage and the loot functions twice.
  if rawget(_G, "CheatMenu_BuildCategories") ~= nil then error("the Hades Cheat Menu is installed (ModImporter): undo it", 0) end
  load_mod()
  game.rows = rows.build(CheatMenu_BuildCategories(), MOD .. "en.sjson", in_run, "Only during an escape attempt.")
  return true
end

function game.version() return "unknown" end -- the game's scripts carry no version
function game.net_mode() return 0 end -- single player only
function game.in_menu() return not (CurrentRun ~= nil and CurrentRun.Hero ~= nil) end

return game
