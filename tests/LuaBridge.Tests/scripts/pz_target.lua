-- LuaTarget script: Project Zomboid's Lua globals as the PZ Cheat Menu's files touch them, in a single player game with a
-- player. Variants set PZ_MENU (main menu: no player) or PZ_MP (multiplayer client) before running this.
-- Kahlua (the game's Lua) has no `next`: it is removed here so json.lua's object encoding needs the adapter's shim.
next = nil

-- print through io with a flush: lua51.dll (LuaJIT) keeps its own C runtime buffer, which LuaTarget never flushes
local function out(s) io.write(s, "\n"); io.flush() end
print = function() end -- the menu's CM.say prints every result

function isClient() return PZ_MP == true end
function getText(key) return key end -- a missing translation comes back as its key (as Actions.vehicleName relies on)
function require(name) out("require " .. tostring(name)) end
-- Core's methods as the game exposes them: one __index table in the class metatables (KahluaUtil.getClassMetatables).
-- quit/exitToMenu leave the world: from then on there is no player.
local quit = false
local core_methods = {
  getVersion = function() return "42.22.2" end,
  quit = function() out("core quit"); quit = true end,
  exitToMenu = function() out("core exitToMenu"); quit = true end,
  quitToDesktop = function() out("core quitToDesktop"); quit = true end,
}
__classmetatables = { [{}] = { __index = { getX = function() end } }, [{}] = { __index = core_methods } }
local core = setmetatable({}, { __index = core_methods })
function getCore() return core end

Events = setmetatable({}, { __index = function(t, name)
  local e = { Add = function() out("event " .. name) end, Remove = function() end }
  rawset(t, name, e)
  return e
end })

-- vanilla UI classes the menu patches at load
ISWorldMap = { onRightMouseUp = function() return false end }
-- menu 1.2.0 wraps IsoPlayer getters in its class metatable and patches ISBaseTimedAction.adjustMaxTime at load
IsoPlayer = { class = {} }
__classmetatables[IsoPlayer.class] = { __index = { isGodMod = function() return false end } }
-- menu 1.2.1 wraps ItemContainer's room check the same way
ItemContainer = { class = {} }
__classmetatables[ItemContainer.class] = { __index = { hasRoomFor = function() return true end, getEffectiveCapacity = function() return 50 end } }
ISBaseTimedAction = { adjustMaxTime = function(_, t) return t end }
ISPostDeathUI = { createChildren = function() end, prerender = function() end, onGainJoypadFocus = function() end,
  onJoypadReactivate = function() end, onJoypadBeforeDeactivate = function() end, instance = {} }

local moddata = {}
-- the save's own sandbox values: power already never shuts off in this save, water does after 14 days
local sandbox = { ElecShutModifier = 2147483647, WaterShutModifier = 14 }
ModData = { getOrCreate = function(k) moddata[k] = moddata[k] or {}; return moddata[k] end,
  exists = function(k) return moddata[k] ~= nil end }
-- a save in which the menu was used before, with God Mode stored on
if PZ_STORED then moddata.PZCheatMenu = { toggles = { god = true } } end
-- the PZ Cheat Menu mod itself is on: its Core.lua made the global
if PZ_MOD then PZCheatMenu = {} end
function getSandboxOptions()
  return { getElecShutModifier = function() return sandbox.ElecShutModifier end,
    getWaterShutModifier = function() return sandbox.WaterShutModifier end,
    set = function(_, k, v) sandbox[k] = v end, toLua = function() end, doesPowerGridExist = function() return true end }
end
function getWorld() return { setHydroPowerOn = function() end } end

local player = {
  isDead = function() return false end,
  getNutrition = function() return { getWeight = function() return 80 end } end,
  getInventory = function() return { AddItem = function(_, it) out("additem " .. it.full) end } end,
  -- Unlimited Carry raises the weight limit since menu 1.2.0
  getMaxWeightBase = function() return 8 end, setMaxWeightBase = function(_, v) out("setMaxWeightBase " .. tostring(v)) end,
}
for _, setter in ipairs({ "setGodMod", "setInvisible", "setUnlimitedCarry" }) do
  player[setter] = function(_, on) out(setter .. " " .. tostring(on)) end
end
function getPlayer() if PZ_MENU or quit then return nil end return player end
function getSpecificPlayer(n) if n == 0 then return getPlayer() end end
function instanceItem(full) return { full = full, getType = function() return full:match("[^.]+$") end } end
function getItemNameFromFullType(full) return full end

-- The test drives the game through lua\cmd.txt (one command name), answered with "cmd <name> done".
local function snap(label) return { label = label, reason = "manual", items = {}, x = 1, y = 2, z = 0, perks = {}, traits = {}, recipes = {} } end
local commands = {
  quit = function() getCore():quit() end,
  snaps = function() local d = ModData.getOrCreate("PZCheatMenu"); d.snapshots = { snap("A"), snap("B"), snap("C") } end,
  -- SC.take at the slot limit: the new one is appended and the oldest dropped (SecondChance.lua:76-81)
  autosnap = function() local l = ModData.getOrCreate("PZCheatMenu").snapshots; table.insert(l, snap("D")); table.remove(l, 1) end,
  wps = function() local wp = function(n) return { name = n, x = 1, y = 2, z = 0 } end; ModData.getOrCreate("PZCheatMenu").waypoints = { wp("A"), wp("B"), wp("C") } end,
  -- a delete from the menu's own window (or another K78 list) shifts every later position
  dropwp = function() table.remove(ModData.getOrCreate("PZCheatMenu").waypoints, 1) end,
  -- whether the save has the menu's ModData, without creating it; and the host's last state (nil before its first tick)
  hasdata = function() out("hasdata " .. tostring(moddata.PZCheatMenu ~= nil)) end,
  hoststate = function() out("hoststate " .. tostring(TRAINER_HOST and TRAINER_HOST.last_state)) end,
  dump = function()
    local d = ModData.getOrCreate("PZCheatMenu")
    local labels = {}
    for _, s in ipairs(d.snapshots or {}) do labels[#labels + 1] = s.label end
    out("snapshots " .. table.concat(labels, ","))
    local names = {}
    for _, w in ipairs(d.waypoints or {}) do names[#names + 1] = w.name end
    out("waypoints " .. table.concat(names, ","))
    out("revive " .. tostring(d.reviveButton))
    out("elec " .. sandbox.ElecShutModifier .. " water " .. sandbox.WaterShutModifier)
  end,
}
function frame()
  if not TRAINER_DIR then return end
  local f = io.open(TRAINER_DIR .. "lua\\cmd.txt", "r")
  if not f then return end
  local name = f:read("*l")
  f:close()
  os.remove(TRAINER_DIR .. "lua\\cmd.txt")
  commands[name]()
  out("cmd " .. name .. " done")
end
