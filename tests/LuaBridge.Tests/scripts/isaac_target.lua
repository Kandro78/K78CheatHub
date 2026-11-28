-- LuaTarget script: The Binding of Isaac (Repentance+) without mods, cut down to what the Cheat Menu's main.lua and the
-- adapter touch. The callback plumbing is the game's own (resources\scripts\main.lua: RegisterMod, AddPriorityCallback,
-- _RunCallback); frame() is the engine running the enabled callbacks: a run is going from frame 3, updates and renders.
-- Prints what the test reads back: player changes, console commands, Isaac.RegisterMod and the mod-data calls.
-- Variant: ISAAC_MOD_ON (the Cheat Menu mod enabled: its global is there before the trainer).
local function print(s) io.write(s, "\n"); io.flush() end
local frames = 0

-- Enums: the values the mod and the adapter use are the game's (enums.lua); any other name gets a number of its own.
local next_enum = 1000
local function enum(t)
  return setmetatable(t, { __index = function(self, k) next_enum = next_enum + 1; rawset(self, k, next_enum); return next_enum end })
end
ModCallbacks = enum({ MC_POST_UPDATE = 1, MC_POST_RENDER = 2, MC_POST_PEFFECT_UPDATE = 4, MC_EVALUATE_CACHE = 8,
  MC_ENTITY_TAKE_DMG = 11, MC_POST_CURSE_EVAL = 12, MC_INPUT_ACTION = 13, MC_POST_GAME_STARTED = 15, MC_PRE_GAME_EXIT = 17,
  MC_POST_NEW_LEVEL = 18, MC_POST_NEW_ROOM = 19, MC_POST_TEAR_UPDATE = 40, MC_GET_PILL_EFFECT = 65,
  MC_PRE_SPAWN_CLEAN_AWARD = 70 })
CallbackPriority = { IMPORTANT = -200, EARLY = -100, DEFAULT = 0, LATE = 100 }
Keyboard = { KEY_INSERT = 260, KEY_F1 = 290 }
PillColor = enum({ PILL_BLUE_BLUE = 1, NUM_STANDARD_PILLS = 14, PILL_GOLD = 14, PILL_GIANT_FLAG = 0x800 })
CacheFlag = enum({ CACHE_ALL = 0xFFFF })
ItemType = enum({ ITEM_PASSIVE = 1, ITEM_ACTIVE = 3, ITEM_FAMILIAR = 4 })
TrinketType = enum({ TRINKET_GOLDEN_FLAG = 0x8000 })
for _, name in ipairs({ "ButtonAction", "PickupVariant", "RoomType", "SoundEffect", "CollectibleType", "GridRooms",
  "TearFlags", "EntityType", "EntityFlag", "GridEntityType", "ActiveSlot", "UseFlag", "RoomTransitionAnim", "LevelStage",
  "ItemPoolType", "InputHook", "ItemConfig", "Direction", "Card", "PillEffect", "EntityPartition", "LevelCurse" }) do
  _G[name] = enum({})
end

-- Engine objects nothing here reads: every field is a function returning another one.
local any
any = setmetatable({}, { __index = function() return function() return any end end, __call = function() return any end })
for _, name in ipairs({ "Font", "Sprite", "KColor", "Color", "Vector", "SFXManager", "RNG" }) do
  _G[name] = function() return any end
end
Input = any
Options = {}
function Random() return 1 end

-- Items: three of each, as the game's ItemConfig lists them (Size, ids from 1; pill effects from 0).
local function cfg_list(n) return { Size = n } end
local NAMES = { "#THE_SAD_ONION_NAME", "#THE_INNER_EYE_NAME", "#SPOON_BENDER_NAME" }
local config = {
  GetCollectibles = function() return cfg_list(4) end,
  GetCollectible = function(_, id) return NAMES[id] and { Name = NAMES[id], Quality = id, Type = 1, Hidden = false, GfxFileName = "" } end,
  GetTrinkets = function() return cfg_list(3) end,
  GetTrinket = function(_, id) return (id == 1 or id == 2) and { Name = id == 1 and "#SWALLOWED_PENNY_NAME" or "#PETRIFIED_POOP_NAME" } end,
  GetCards = function() return cfg_list(2) end,
  GetCard = function(_, id) return id == 1 and { Name = "#THE_FOOL_NAME", CardType = 0 } end,
  GetPillEffects = function() return cfg_list(2) end,
  GetPillEffect = function(_, id) return (id == 0 or id == 1) and { Name = id == 0 and "#BAD_GAS_NAME" or "#BAD_TRIP_NAME" } end,
}

local coins, items = 20, { [1] = 1 }
local player = { Variant = 0, Position = any, Damage = 3.5, MaxFireDelay = 10, MoveSpeed = 1, TearRange = 260,
  ShotSpeed = 1, Luck = 0, ControllerIndex = 0 }
function player:GetName() return "Isaac" end
function player:GetNumCoins() return coins end
function player:AddCoins(n) coins = coins + n; print("coins " .. coins) end
function player:GetNumBombs() return 99 end
function player:GetNumKeys() return 99 end
function player:AddCacheFlags() end
function player:EvaluateItems() print("evaluate") end
function player:AddCollectible(id) items[id] = (items[id] or 0) + 1; print("collectible " .. id) end
function player:GetCollectibleNum(id) return items[id] or 0 end
function player:HasCollectible(id) return (items[id] or 0) > 0 end
function player:RemoveCollectible(id) items[id] = (items[id] or 1) - 1; print("removed " .. id) end
function player:GetTrinket() return 0 end

local room = setmetatable({ IsClear = function() return false end }, { __index = any })
local level = setmetatable({}, { __index = any })
local pool = setmetatable({ GetPillEffect = function() return -1 end }, { __index = any })
local the_game = {
  GetNumPlayers = function() return frames >= 3 and 1 or 0 end,
  GetRoom = function() return room end,
  GetLevel = function() return level end,
  GetItemPool = function() return pool end,
  IsGreedMode = function() return false end,
  IsPaused = function() return false end,
}
function Game() return the_game end

Isaac = {
  GetPlayer = function(i) if frames >= 3 and i == 0 then return player end end,
  GetItemConfig = function() return config end,
  ExecuteCommand = function(cmd) print("command " .. cmd) end,
  DebugString = function(s) print("debug " .. s) end,
  RegisterMod = function(_, name) print("Isaac.RegisterMod " .. name) end,
  SaveModData = function() print("Isaac.SaveModData") end,
  LoadModData = function() print("Isaac.LoadModData") return "" end,
  HasModData = function() print("Isaac.HasModData") return false end,
  RemoveModData = function() print("Isaac.RemoveModData") end,
  SetBuiltInCallbackState = function(id, on) print("callback state " .. id .. " " .. tostring(on)) end,
}

-- From the game's resources\scripts\main.lua (the parts a mod reaches).
function RegisterMod(modname, apiversion)
  local mod = {
    Name = modname,
    AddCallback = function(self, callbackId, fn, param) Isaac.AddCallback(self, callbackId, fn, param) end,
    AddPriorityCallback = function(self, callbackId, priority, fn, param) Isaac.AddPriorityCallback(self, callbackId, priority, fn, param) end,
    RemoveCallback = function(self, callbackId, fn) Isaac.RemoveCallback(self, callbackId, fn) end,
    SaveData = function(self, data) Isaac.SaveModData(self, data) end,
    LoadData = function(self) return Isaac.LoadModData(self) end,
    HasData = function(self) return Isaac.HasModData(self) end,
    RemoveData = function(self) Isaac.RemoveModData(self) end,
  }
  Isaac.RegisterMod(mod, modname, apiversion)
  return mod
end

local Callbacks = {}
function _RunCallback(callbackId, param, ...)
  for _, v in ipairs(Callbacks[callbackId] or {}) do
    if not param or not v.Param or param == -1 or v.Param == -1 or param == v.Param then
      local result = v.Function(v.Mod, ...)
      if result ~= nil then return result end
    end
  end
end
function Isaac.AddPriorityCallback(mod, callbackId, priority, fn, param)
  assert(type(priority) == "number" and type(fn) == "function", "bad callback")
  print("callback " .. callbackId .. " " .. priority .. " " .. tostring(mod.Name))
  local callbacks = Callbacks[callbackId] or {}
  Callbacks[callbackId] = callbacks
  local wasEmpty = #callbacks == 0
  local pos = #callbacks + 1
  for i = #callbacks, 1, -1 do
    if callbacks[i].Priority <= priority then break else pos = pos - 1 end
  end
  table.insert(callbacks, pos, { Mod = mod, Function = fn, Priority = priority, Param = param })
  if wasEmpty then Isaac.SetBuiltInCallbackState(callbackId, true) end
end
function Isaac.AddCallback(mod, callbackId, fn, param) Isaac.AddPriorityCallback(mod, callbackId, CallbackPriority.DEFAULT, fn, param) end
function Isaac.RemoveCallback(mod, callbackId, fn)
  local callbacks = Callbacks[callbackId] or {}
  for i = #callbacks, 1, -1 do if callbacks[i].Function == fn then table.remove(callbacks, i) end end
end

-- As in the game, main.lua (debug build off) takes these away from mods.
debug, dofile, loadfile, load = nil, nil, nil, nil

if ISAAC_MOD_ON then CheatMenuMod = { internals = {} } end

-- The engine calls only the callbacks that are on; a run is going from frame 3 (the game started there).
function frame()
  frames = frames + 1
  if frames == 3 then _RunCallback(ModCallbacks.MC_POST_GAME_STARTED, nil, false) end
  if frames >= 3 then _RunCallback(ModCallbacks.MC_POST_UPDATE) end
  _RunCallback(ModCallbacks.MC_POST_RENDER)
  if ISAAC_RESET_AT and frames == ISAAC_RESET_AT then reset_state = true end
end
