-- Hades II adapter: runs the Hades II Cheat Menu's own main.lua (lua\mod\, copied from the mod's repo at build time) and
-- turns the tabs its BuildCategories makes into app rows (shared with Hades: rows.lua). The mod is a Hell2Modding
-- plugin; a clean game has no Hell2Modding, so `rom` gets stand-ins for the load only: rom.game is the game's _G (the
-- plugin's G), and rom.gui/ImGui take the F8 / L3 + R3 draw callback without ever calling it (no in-game screen).
-- The game rebuilds its Lua state on every save load; the bridge then runs init.lua again and this adapter starts over.
-- Saving needs nothing here: SaveLogic.lua Save() writes only the globals in GlobalSaveWhitelist.
local MOD = TRAINER_DIR .. "lua\\mod\\"
local rows = trainer_dofile(TRAINER_DIR .. "lua\\rows.lua")

-- What the mod's load and its rows need. RoomLogic.lua is the game's entry script: it imports the others first and
-- defines GetRarityChances near its end, in one call, so once that exists the game's scripts are loaded.
local NEEDS = { "SetConfigOption", "UpdateConfigOptionCache", "GetRarityChances", "ManaDelta", "GetEligibleLootNames",
  "LootData", "ResourceData", "ResourceDisplayOrderData", "ScreenData" }

-- The mod's InRun (a local there): CurrentRun also exists in the Crossroads, where CurrentHubRoom is set.
local function in_run()
  return CurrentHubRoom == nil and CurrentRun ~= nil and CurrentRun.Hero ~= nil and CurrentRun.Hero.ObjectId ~= nil
end

-- BuildCategories is a local of main.lua: reach it through the upvalues of the draw callback the mod registers
-- (callback -> OpenCheatMenu -> BuildScreen -> BuildCategories). The game opens the debug library (InitLua: luaopen_debug).
local function find_upvalue(fn, name, seen)
  if seen[fn] then return nil end
  seen[fn] = true
  local i = 1
  while true do
    local n, v = debug.getupvalue(fn, i)
    if n == nil then return nil end
    if n == name and type(v) == "function" then return v end
    if type(v) == "function" then
      local found = find_upvalue(v, name, seen)
      if found then return found end
    end
    i = i + 1
  end
end

local function load_mod()
  local draw
  local old = rawget(_G, "rom")
  rawset(_G, "rom", {
    game = _G,
    ImGuiKey = {},
    gui = { add_always_draw_imgui = function(fn) draw = fn end, is_open = function() return false end },
  })
  local ok, err = pcall(trainer_dofile, MOD .. "main.lua")
  rawset(_G, "rom", old)
  if not ok then error(err, 0) end
  local build = draw and find_upvalue(draw, "BuildCategories", {})
  if not build then error("BuildCategories not found in the mod's main.lua", 0) end
  return build
end

local game = { name = "Hades II", rows = {} }

function game.ready()
  for _, n in ipairs(NEEDS) do if rawget(_G, n) == nil then return false end end
  -- Hell2Modding with the mod already ran it in this state: a second copy would wrap everything twice.
  if rawget(_G, "CheatMenu_PressItem") ~= nil then error("the Hades II Cheat Menu is loaded (Hell2Modding on): turn it off", 0) end
  game.rows = rows.build(load_mod()(), MOD .. "en.sjson", in_run, "Only during a Night.")
  return true
end

function game.version() return "unknown" end -- the game's scripts carry no version
function game.net_mode() return 0 end -- single player only
function game.in_menu() return not (CurrentRun ~= nil and CurrentRun.Hero ~= nil) end

return game
