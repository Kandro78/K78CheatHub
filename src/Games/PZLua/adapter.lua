-- Project Zomboid adapter: runs the PZ Cheat Menu's own Core, Actions, SecondChance and Loops (lua\PZCheatMenu\, copied
-- unchanged from the mod's repo at build time; UI.lua and PZCheatMenu_Main.lua are not used) in the game's Kahlua state
-- and maps the menu's tabs to app rows. The game makes a new Lua state per game start; the module runs init.lua again there.
-- The menu's files are loaded on the first apply, action or list in a game (or a read while the app is connected to a save
-- that already has the menu's ModData), never in the main menu, never on a multiplayer client (rows refuse there) and never
-- with no app connected (the jar stays after Disconnect and serves every later world): Loops.lua and SecondChance.lua then register their handlers with the game's
-- own Events (OnPlayerUpdate, OnCreatePlayer, EveryHours, OnHitZombie, OnPlayerDeath, ...), which the game fires as for
-- the mod, so the per-tick toggles, auto snapshots and the death intercept need nothing from the host's ticks.
local G = getfenv and getfenv(0) or _G
local DIR = TRAINER_DIR .. "lua\\PZCheatMenu\\"
local FILES = { "Core", "Actions", "SecondChance", "Loops" }

-- Kahlua has no `next` (Task 2 report, section 4); json.lua calls next(t) for every non-array table.
if rawget(G, "next") == nil then
  rawset(G, "next", function(t, k)
    local found = k == nil
    for key, v in pairs(t) do
      if found then return key, v end
      if rawequal(key, k) then found = true end
    end
    return nil
  end)
end

-- Texts the player sees in the game (death dialog, revive button): a clean game has no mod translations, and getText
-- returns the key. The rest of the menu's messages are only printed or replaced by the app's "<row>: done".
local EN = {
  Btn_Revive = "SECOND CHANCE",
  Btn_Revive_tt = "Continue as this character, restored to the last snapshot.",
  Dlg_Text = "Second Chance: you were about to die and have been healed.",
  Dlg_Last = "Last snapshot: %1",
  Dlg_NoSnapshot = "There is no snapshot yet, so you keep playing here.",
  Dlg_Restore = "Restore Snapshot",
  Dlg_Keep = "Keep Playing",
  Msg_PickSpot = "Click a square in the world.",
  -- the menu's "nothing done" answers: reported as errors, the row stays usable
  Msg_NothingHeld = "You are not holding anything.",
  Msg_NothingToRefill = "Nothing in your hands can be refilled.",
  Msg_NoVehicle = "No vehicle nearby.",
  Msg_NoSpace = "No free spot for the vehicle nearby.",
  Msg_NoGasTank = "This vehicle has no gas tank.",
}
local REFUSALS = { Msg_NothingHeld = true, Msg_NothingToRefill = true, Msg_NoVehicle = true, Msg_NoSpace = true, Msg_NoGasTank = true }

local CM, last_key, load_error
local quitting = false

-- Ruling R3: the game saves the player (Java flags such as God Mode) and the world's ModData in IngameState.updateInternal
-- once Core.exiting is set, i.e. a frame after getCore():quit() (D:\pz-decomp: Core.quit sets exiting when a player exists;
-- IngameState.updateInternal then PlayerDB.saveLocalPlayersForce, GameWindow.save -> OnSave -> GlobalModData.save). No Lua
-- event fires before that save (OnSave comes after the player save), so the Lua-side callers of Core.quit, exitToMenu and
-- quitToDesktop (escape menu, death screen, server-disconnect dialog) are wrapped through the class metatables
-- (KahluaUtil.getClassMetatables: env.__classmetatables[class].__index holds the methods Lua calls): before the game's method
-- runs, the host switches off what it applied this session, and the state counts as menu from then on so no tick re-applies.
-- shortcut: closing the window (GameWindow.closeRequested from Java) saves without any Lua call and is not covered.
local function hook_quit()
  local metas = rawget(G, "__classmetatables")
  if type(metas) ~= "table" then return end
  for _, mt in pairs(metas) do
    local idx = type(mt) == "table" and rawget(mt, "__index")
    if type(idx) == "table" and rawget(idx, "quit") and rawget(idx, "exitToMenu") and rawget(idx, "quitToDesktop") then
      for _, name in ipairs({ "quit", "exitToMenu", "quitToDesktop" }) do
        local orig = rawget(idx, name)
        rawset(idx, name, function(...)
          if not quitting then
            quitting = true
            local host = rawget(G, "TRAINER_HOST")
            if host then pcall(host.switch_off_applied, host) end
          end
          return orig(...)
        end)
      end
      return
    end
  end
end

local function load_menu()
  -- the PZ Cheat Menu mod itself is on (its Core.lua made the global): both would drive the same table and ModData
  if rawget(G, "PZCheatMenu") ~= nil then
    load_error = "the PZ Cheat Menu mod is on: turn it off in Mods, then load the save again"
    error(load_error, 0)
  end
  -- The files `require "PZCheatMenu/..."` each other, which the game's require can't find (the mod isn't installed): those
  -- are skipped (loaded here in order), vanilla ones (ISUI/Maps/ISWorldMap, ...) go to the game's require.
  local req = rawget(G, "require")
  rawset(G, "require", function(name)
    if type(name) == "string" and string.find(name, "^PZCheatMenu/") then return end
    return req(name)
  end)
  local ok, err = pcall(function()
    for _, f in ipairs(FILES) do trainer_dofile(DIR .. f .. ".lua") end
  end)
  rawset(G, "require", req)
  if not ok then load_error = tostring(err); error(load_error, 0) end
  local cm = rawget(G, "PZCheatMenu")
  local t = cm.t
  cm.t = function(key, a, b, c, d)
    last_key = key
    local s = t(key, a, b, c, d)
    if s == "UI_PZCM_" .. key and EN[key] then
      local args = { a, b, c, d }
      s = string.gsub(EN[key], "%%(%d)", function(n) return tostring(args[tonumber(n)]) end)
    end
    return s
  end
  CM = cm
  hook_quit()
end

local function menu()
  if not CM then
    if isClient() then error("single player only", 0) end
    -- a failed load is not retried in this state: it could have half-run the files; every row reports it
    if load_error then error(load_error, 0) end
    load_menu()
  end
  return CM
end
local function live() return CM ~= nil and getPlayer() ~= nil end
-- Reads (on entering a world) show the save's values only to a connected app, and only once the menu runs or the save already
-- has its ModData: a read never loads the menu into a save that hasn't got it (Loops' CM.data() would write the PZCheatMenu
-- table into global_mod_data.bin), and with no app a toggle stored on in the save is not reported, which the host would
-- re-apply every tick and the menu's Loops would act on.
local function readable()
  local host = rawget(G, "TRAINER_HOST")
  return host ~= nil and host.connected and (CM ~= nil or ModData.exists("PZCheatMenu"))
end

-- "k=v;k=v" from the app's input fields
local function fields(text)
  local t = {}
  string.gsub(text or "", "([^;=]+)=([^;]*)", function(k, v) t[k] = v end)
  return t
end
local function clamp(v, lo, hi) return math.max(lo, math.min(hi, v)) end
-- A typed number: the default only for an empty field; "1,000" or "abc" is refused, not read as the default.
local function num(text, default, what)
  if text == nil or text == "" then return default end
  local n = tonumber(text)
  if not n then error(what .. ": not a number (no thousands separators)", 0) end
  return n
end

local function run(name, fn)
  local ok, err = pcall(function() menu(); last_key = nil; fn() end)
  if not ok then error({ input = name .. ": " .. tostring(err) }) end
  if REFUSALS[last_key] then error({ input = EN[last_key] }) end
  return name .. ": done"
end

local rows = {}
local group
local function add(r) r.group = group; rows[#rows + 1] = r; return r end

-- The menu's toggles (A.toggles ids) through A.setToggle, every tick while on (as the host keeps toggles on). Read: a toggle
-- stored on in the save's ModData shows on; never forced off by a read, which could undo a switch the host has not applied yet.
local function toggle(id, name, tip)
  add({ id = "pz." .. id, name = name, tip = tip, kind = "toggle",
    apply = function() menu().A.setToggle(id, true) end,
    off = function() menu().A.setToggle(id, false) end,
    read = function() if readable() and menu().isOn(id) then return 1 end end })
end
-- A toggle on a save setting (ModData flag, sandbox option): get() and set(on). Off undoes only what this session switched
-- on (a save whose own value is already on, or the revive button's default, stays), and only with a player there (the death
-- screen may have none, and is where the revive button is needed).
local changed = {}
local function flag(id, name, tip, get, set)
  add({ id = "pz." .. id, name = name, tip = tip, kind = "toggle",
    apply = function() menu(); if not get() then set(true); changed[id] = true end end,
    off = function() if changed[id] and live() then set(false); changed[id] = nil end end,
    read = function() if readable() then menu(); if get() then return 1 end end end })
end
local function action(id, name, tip, fn, opts)
  local r = add({ id = "pz." .. id, name = name, tip = tip, kind = "action",
    apply = function(verb, args) return run(name, function() fn(args, verb) end) end })
  for k, v in pairs(opts or {}) do r[k] = v end
end
-- A list row: entries() -> { {key, label} }, pick(key, verb, args).
local function list(id, name, tip, verbs, entries, pick, args_hint)
  add({ id = "pz." .. id, name = name, tip = tip, kind = "list", verbs = verbs, args_hint = args_hint,
    entries = function()
      local out = {}
      for i, e in ipairs(entries(menu())) do out[i] = tostring(e[1]) .. "\t" .. e[2] end
      return out
    end,
    apply = function(verb, args, key)
      if key == nil or key == "" then error({ input = "pick an entry first" }) end
      return run(name, function() pick(key, verb, fields(args)) end)
    end })
end
local function data() return menu().data() end
local function stored(key) if readable() then return data()[key] end end
local function A() return menu().A end
local function options(values, label)
  local out = {}
  for i, v in ipairs(values) do out[i] = label(v) .. "=" .. tostring(v) end
  return out
end

group = "Player"
toggle("god", "God Mode", "Makes you immune to all damage.")
toggle("invisible", "Invisible", "Zombies don't see or attack you.")
toggle("carry", "Unlimited Carry", "Carry any weight without being encumbered. Bags keep their own capacity.")
toggle("endurance", "Unlimited Endurance", "Never get out of breath.")
add({ id = "pz.fastWalk", name = "Walk and run speed", tip = "Multiplies your walking and running speed.", kind = "number",
  min = 1, max = 3, default = 1, options = options({ 1, 1.5, 2, 3 }, function(m) return m .. "x" end),
  apply = function(v) data().fastWalk = v end,
  off = function() if live() then CM.data().fastWalk = 1 end end,
  read = function() return stored("fastWalk") end })
toggle("noHunger", "No Hunger", "Keeps hunger at zero.")
toggle("noThirst", "No Thirst", "Keeps thirst at zero.")
toggle("noFatigue", "No Tiredness", "Keeps fatigue at zero, so you never need to sleep.")
toggle("noBoredom", "No Boredom", "Keeps boredom and unhappiness at zero.")
toggle("noStress", "No Stress", "Keeps stress at zero.")
toggle("noPanic", "No Panic", "Keeps panic at zero.")
toggle("noPain", "No Pain", "Keeps pain at zero. Wounds still need treatment.")
toggle("noSickness", "No Sickness", "Keeps sickness, food sickness and poison at zero and cures colds.")
toggle("noDrunk", "Never Drunk", "Keeps drunkenness at zero.")
toggle("noWet", "Always Dry", "You and your body parts stay dry in rain and water.")
toggle("comfyTemp", "Comfortable Temperature", "Keeps your body temperature at 37 C, so you never freeze or overheat.")
action("heal", "Heal All", "Heals every injury, fracture and infection, including the zombie infection.", function() A().healAll() end)
add({ id = "pz.weight", name = "Weight (kg)", tip = "30 to 130 kg. Weight traits such as Low Weight or High Weight follow the new weight.",
  kind = "number", min = 30, max = 130,
  apply = function(v) A().setWeight(v) end,
  read = function() local p = getPlayer(); return p and p:getNutrition():getWeight() end })
local function perk(key)
  for _, e in ipairs(A().perkList()) do if tostring(e.perk) == key then return e.perk end end
  error("the list changed, pick the skill again", 0)
end
list("skills", "Skills", "Set Level: the chosen skill to the level (0 to 10). Add XP: this much XP (no multipliers).",
  { "Set Level", "Add XP" },
  function(cm)
    local out = {}
    for i, e in ipairs(cm.A.perkList()) do out[i] = { tostring(e.perk), e.name .. " (" .. e.cat .. ")" } end
    return out
  end,
  function(key, verb, a)
    if verb == 1 then A().addPerkXP(perk(key), num(a.xp, 0, "XP"))
    else
      local level = tonumber(a.level)
      if not level then error("enter a level (0 to 10)", 0) end
      A().setPerkLevel(perk(key), level)
    end
  end, "Level=level;XP=xp")
action("maxSkills", "Max All Skills", "Sets every skill to level 10.", function() A().maxAllSkills() end)
list("traits", "Traits", "Gives you or removes the chosen trait.", { "Add", "Remove" },
  function(cm)
    local out = {}
    for i, e in ipairs(cm.A.traitList()) do out[i] = { tostring(e.def:getType()), (e.good and "+ " or "- ") .. e.name } end
    return out
  end,
  function(key, verb)
    for _, e in ipairs(A().traitList()) do
      if tostring(e.def:getType()) == key then A().setTrait(e.def, verb ~= 1) return end
    end
    error("the list changed, pick the trait again", 0)
  end)

group = "Items"
list("spawnItem", "Spawn Items", "Puts the selected item into your inventory (1 to 100).", { "Spawn" },
  function(cm)
    local out = {}
    for i, e in ipairs(cm.A.itemList()) do out[i] = { e.full, e.cat ~= "" and (e.name .. "  -  " .. e.cat) or e.name } end
    return out
  end,
  function(key, _, a) A().spawnItem(key, num(a.qty, 1, "Quantity")) end, "Quantity=qty")
action("repairHeld", "Repair Held Items", "Restores the items in your hands to full condition.", function() A().repairHeld() end)
action("refillHeld", "Refill Held Items", "Refills the fluid, charge or ammunition of the items in your hands.", function() A().refillHeld() end)
toggle("durability", "Unlimited Durability", "Held weapons and tools and worn clothing stay at full condition.")
toggle("ammo", "Unlimited Ammo", "Firearms never use up ammunition.")
toggle("freshFood", "Food Never Spoils", "Food in your inventory and bags stays fresh.")
action("kit", "Starter Kits", "Adds every item of the selected kit to your inventory.", function(args)
  for _, k in ipairs(A().kits) do if k.id == args then A().giveKit(k) return end end
  error("unknown kit " .. tostring(args), 0)
end, { options = { "Survival=survival", "Mechanic=mechanic", "Carpenter=carpenter", "Medic=medic", "Weapons=weapons" },
  verbs = { "Give Kit" } })

group = "World"
local hours = {}
for h = 0, 23 do hours[#hours + 1] = string.format("%02d:00=%d", h, h) end
action("setTime", "Set Time", "Sets the time of day.", function(args) A().setHour(tonumber(args) or 9) end, { options = hours })
action("skipDays", "Skip Days", "Moves the calendar forward (1 to 365 days). Power and water shutoff and other day-based events move with it.",
  function(args) A().skipDays(clamp(num(fields(args).days, 1, "Days"), 1, 365)) end, { args_hint = "Days=days" })
action("season", "Set Season", "Jumps to the middle of the chosen season.", function(args) A().setSeason(tonumber(args) or 1) end,
  { options = { "Spring=1", "Summer=2", "Autumn=3", "Winter=4" } })
add({ id = "pz.gameSpeed", name = "Game speed", tip = "Speed of the game at the normal speed button. The fast-forward buttons keep their own speeds.",
  kind = "number", min = 0.5, max = 3, default = 1, options = options({ 0.5, 1, 2, 3 }, function(m) return m .. "x" end),
  apply = function(v) A().setGameSpeed(v) end,
  off = function() if live() then CM.A.setGameSpeed(1) end end,
  read = function() return stored("gameSpeed") or 1 end })
action("weather", "Weather", "Starts the chosen weather (storms last about 6 hours).", function(args) A().weather(args) end,
  { options = { "Clear sky=clear", "Rain=rain", "Thunderstorm=storm", "Tropical storm=tropical", "Blizzard=blizzard" }, verbs = { "Start" } })
flag("power", "Electricity Stays On", "The power grid never shuts off in this save. Off restores the save's own setting.",
  function() return CM.A.utilityOn("power") end, function(on) CM.A.setUtility("power", on) end)
flag("water", "Water Stays On", "The tap water never shuts off in this save. Off restores the save's own setting.",
  function() return CM.A.utilityOn("water") end, function(on) CM.A.setUtility("water", on) end)
action("carKey", "Key for Nearest Car", "Finds the nearest vehicle and puts its key into your inventory.", function() A().carKey() end)
action("debugMenu", "Open Debug Menu", "Opens the game's own debug menu without starting the game in debug mode. Developer tools: some can break a save.",
  function() A().openDebugMenu() end)

group = "Zombies"
toggle("noAttack", "Zombies Don't Attack", "Zombies follow you but never attack (the vanilla admin power).")
toggle("freeze", "Freeze Zombies", "Zombies around you stand still and ignore you. Switching it off frees them again.")
toggle("oneHit", "One-Hit Kills", "Every hit you land on a zombie kills it.")
action("clearZombies", "Clear Zombies", "Removes every zombie within the chosen radius.", function(args) A().clearZombies(tonumber(args) or 25) end,
  { options = options({ 10, 25, 50, 100 }, function(v) return v .. " tiles" end) })
action("horde", "Spawn Horde", "Spawns a horde of this size (1 to 500) at this distance (5 to 80 tiles) in a random direction.", function(args)
  local a = fields(args)
  A().spawnHorde(num(a.size, 20, "Size"), clamp(num(a.distance, 30, "Distance"), 5, 80))
end, { args_hint = "Size=size;Distance=distance" })
action("hordeSpot", "Spawn Horde at a Spot", "Then click a square in the game world: the horde (this size) spawns there.", function(args)
  local n = num(fields(args).size, 20, "Size")
  A().pickSquare(function(sq) CM.A.hordeAt(sq, n) end)
end, { args_hint = "Size=size" })

group = "Travel"
toggle("mapTeleport", "Teleport from the World Map", "Right-click a spot on the world map (M) and choose Teleport Here.")
action("teleportSpot", "Teleport to a Spot", "Then click a square in the game world to teleport there.", function()
  A().pickSquare(function(sq) CM.A.teleport(sq:getX(), sq:getY(), sq:getZ()) end)
end)
action("revealMap", "Reveal Whole Map", "Marks the whole world map as known, as if you had read every map.", function() A().revealMap() end)
action("saveWaypoint", "Save Position", "Saves where you stand as a waypoint of this save (empty name: its coordinates).",
  function(args) A().saveWaypoint(fields(args).name) end, { args_hint = "Name=name" })
list("waypoints", "Waypoints", "Teleports you to the selected waypoint, or deletes it.", { "Teleport", "Delete" },
  function(cm)
    local out = {}
    for i, w in ipairs(cm.A.waypoints()) do
      out[i] = { tostring(w), w.name .. "  -  " .. w.x .. ", " .. w.y .. (w.z ~= 0 and (", " .. w.z) or "") }
    end
    return out
  end,
  function(key, verb)
    -- keyed by the waypoint itself (as the menu's UI.lua): a delete shifts every later position
    local i, w
    for n, x in ipairs(A().waypoints()) do if tostring(x) == key then i, w = n, x end end
    if not w then error("the waypoint is gone, pick one again", 0) end
    if verb == 1 then table.remove(A().waypoints(), i) else A().teleport(w.x, w.y, w.z) end
  end)

group = "Vehicles"
action("repairVehicle", "Repair Vehicle", "Fully repairs the vehicle you are in or the nearest one.", function() A().repairVehicle() end)
action("refuel", "Refuel", "Fills the gas tank of the vehicle you are in or the nearest one.", function() A().refuelVehicle() end)
toggle("mechanics", "Mechanics Cheat", "Adds the game's CHEAT options to the vehicle mechanics window.")
toggle("vehGod", "Indestructible Vehicle", "The vehicle you sit in repairs itself right after any damage.")
toggle("vehFuel", "Unlimited Fuel", "The gas tank of the vehicle you sit in stays full.")
list("spawnVehicle", "Spawn Vehicle", "Spawns the selected vehicle in front of you, with its key.", { "Spawn" },
  function(cm)
    local out = {}
    for i, e in ipairs(cm.A.vehicleList()) do out[i] = { e.full, e.name } end
    return out
  end,
  function(key) A().spawnVehicle(key) end)

group = "Building"
toggle("build", "Build Without Materials", "Build anything from the build menu without materials or the required skill. Hand crafting still needs its ingredients; Instant Actions makes it immediate.")
toggle("instant", "Instant Actions", "Building, crafting and other timed actions finish instantly.")
toggle("recipes", "Know All Recipes", "You know every recipe without reading.")

group = "Second Chance"
list("snapshots", "Snapshots", "Restore: back to the snapshot, fully healed, at its position; your current inventory is replaced. Delete: removes it.",
  { "Restore", "Delete" },
  function(cm)
    local out, l = {}, cm.SC.list()
    for i = #l, 1, -1 do
      local s = l[i]
      out[#out + 1] = { tostring(s), s.label .. (s.reason == "auto" and " (auto)" or "") .. "  -  " .. #s.items .. " items  -  " .. s.x .. ", " .. s.y }
    end
    return out
  end,
  function(key, verb)
    -- keyed by the snapshot itself (as the menu's SC.indexOf): an automatic one at the slot limit shifts every position
    local i
    for n, s in ipairs(menu().SC.list()) do if tostring(s) == key then i = n end end
    if not i then error("the snapshot is gone, pick one again", 0) end
    if verb == 1 then CM.SC.delete(i) else CM.SC.restore(i) end
  end)
action("takeSnapshot", "Take Snapshot", "Saves your skills, XP, traits, recipes, inventory and position.", function() menu().SC.take("manual") end)
add({ id = "pz.autoSnap", name = "Automatic snapshots", tip = "Take a snapshot automatically every few in-game hours.", kind = "number",
  min = 0, max = 24, options = options({ 0, 1, 3, 6, 12, 24 }, function(h) return h == 0 and "Off" or ("Every " .. h .. " hours") end),
  apply = function(v) local d = data(); d.autoHours = v; d.hoursSinceSnap = 0 end,
  read = function() return stored("autoHours") end })
add({ id = "pz.slots", name = "Snapshots to keep", tip = "How many snapshots to keep. The oldest is dropped first.", kind = "number",
  min = 3, max = 20, options = options({ 3, 5, 10, 20 }, tostring),
  apply = function(v) data().slotLimit = v end,
  read = function() return stored("slotLimit") end })
flag("intercept", "Intercept Death", "When your health gets critical you are healed and asked whether to restore the last snapshot or keep playing.",
  function() return CM.data().deathIntercept end, function(on) CM.data().deathIntercept = on end)
flag("revive", "Revive on Death Screen", "Adds a Second Chance button to the death screen that brings your character back as in the last snapshot.",
  function() return CM.data().reviveButton end, function(on) CM.data().reviveButton = on end)
-- Dropped: All Cheats Off (the app's Reset and disconnect switch its rows off; the host would switch the toggles straight
-- back on), the F8 key option, the window's search boxes and category filter (the app's filter box), the trait has/hasn't
-- label and the status line.

local game = { name = "Project Zomboid", rows = rows }
function game.version() return getCore():getVersion() end
function game.net_mode() return isClient() and 1 or 0 end -- the menu's own rule: single player only
function game.in_menu() return quitting or getPlayer() == nil end

return game
