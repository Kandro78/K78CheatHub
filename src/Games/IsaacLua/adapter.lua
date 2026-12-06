-- The Binding of Isaac: Repentance+ adapter: runs the Isaac Cheat Menu's own main.lua (lua\mod\, copied from the mod's
-- repo at build time) and turns its menu pages into app rows. The game's Lua is 5.3 (Lua5.3.3r.dll), but this file keeps
-- to the 5.1/5.2/5.3 subset like the rest of src\Lua.
-- Frames: without mods the game calls no Lua function per frame, only lua_gc on room loads (bridge.txt hooks both). The
-- first frame registers a render and an update callback through the game's own Lua (Isaac.AddPriorityCallback, from
-- resources\scripts\main.lua), which gives a frame on every render after that.
-- Achievements: the game blocks them when a folder mod is enabled or the debug console option is on (static analysis of
-- isaac-ng.exe). Neither is touched here: the mod's code gets a RegisterMod that never calls Isaac.RegisterMod, its
-- SaveData/LoadData/RemoveData are stubs (no file in data\cheatmenu\), and console commands go through
-- Isaac.ExecuteCommand as in the mod. The mod's menu callbacks (input, render) are not registered: the menu never opens.
-- Everything that touches the game runs in the update callback, as the mod's own menu does (later()).
local G = getfenv and getfenv(0) or _G
local MOD = TRAINER_DIR .. "lua\\mod\\main.lua"

local game = { name = "The Binding of Isaac Rebirth", rows = {} } -- as the app entry and its games folder

-- Rows the app shows differently: the pickers and their "selected" actions are the browse lists' verbs.
local DROPPED = { ["Give selected item"] = true, ["Spawn selected item on a pedestal"] = true,
  ["Spawn selected trinket"] = true, ["Spawn golden version"] = true, ["Spawn selected card"] = true, ["Close"] = true,
  -- a menu-input setting (mod 2.4); the app never opens the menu
  ["Keyboard only (no controller): OFF"] = true, ["Keyboard only (no controller): ON"] = true }
-- Cycle rows ("Spawn: < Beggar >") and the mod's sel key each one steps.
local CYCLES = { ["Teleport to"] = "teleport", ["Spawn"] = { "machine", "chest" } }
local CYCLE_NAMES = { machine = "Spawn machine", chest = "Spawn chest" }
local BROWSERS = { ["Browse items (search & filters)"] = "item", ["Browse trinkets"] = "trinket",
  ["Browse cards & runes"] = "card", ["Browse pill effects"] = "pill" }

local me = { Name = "Trainer" } -- the callbacks' owner (the game passes it back as self)
local cm                        -- the mod's internals (CheatMenuMod.internals)
local in_run = false            -- an update ran since the last run exit
local callbacks_seen = false    -- a frame came from a callback, not from lua_gc in a room load
local queue, waiting = {}, {}   -- presses for the next update; actions whose message the update after them sends

local function host() return rawget(G, "TRAINER_HOST") end

-- Runs the mod's main.lua with a RegisterMod that keeps it away from the game's mod list and its save file, and the
-- trainer's json for require("json") (the game's json.lua stays unread).
local function load_mod()
  local real_register, real_require = rawget(G, "RegisterMod"), rawget(G, "require")
  local json = trainer_dofile(TRAINER_DIR .. "lua\\json.lua")
  -- The mod's callbacks that draw or open the menu; everything else (cheat effects, run start/exit) is kept.
  local SKIPPED_CALLBACKS = { [ModCallbacks.MC_POST_RENDER] = true, [ModCallbacks.MC_INPUT_ACTION] = true }
  rawset(G, "RegisterMod", function(name)
    local mod = { Name = name }
    function mod:AddCallback(id, fn, param)
      if not SKIPPED_CALLBACKS[id] then Isaac.AddCallback(self, id, fn, param) end
    end
    function mod:AddPriorityCallback(id, priority, fn, param)
      if not SKIPPED_CALLBACKS[id] then Isaac.AddPriorityCallback(self, id, priority, fn, param) end
    end
    function mod:RemoveCallback(id, fn) Isaac.RemoveCallback(self, id, fn) end
    function mod:SaveData() end
    function mod:LoadData() return "" end
    function mod:HasData() return false end
    function mod:RemoveData() end
    return mod
  end)
  rawset(G, "require", function(name) if name == "json" then return json end return real_require(name) end)
  local ok, err = pcall(trainer_dofile, MOD)
  rawset(G, "RegisterMod", real_register)
  rawset(G, "require", real_require)
  if not ok then error(err, 0) end
  local mod = rawget(G, "CheatMenuMod")
  if not (type(mod) == "table" and type(mod.internals) == "table") then error("the mod's internals are missing", 0) end
  return mod.internals
end

local function label_of(entry)
  if type(entry.label) == "function" then return entry.label() end
  return entry.label
end

-- A root page, built fresh (its rows read the game when shown); the menu stays closed.
local function page(name)
  for _, item in ipairs(cm.rootPage.items) do
    if label_of(item) == name .. "  >" then
      local m = cm.menu
      m.page = nil
      item.activate()
      local p = m.page
      m.page, m.cursor, m.stack, m.open = nil, 1, {}, false
      return p
    end
  end
  error("page " .. name .. " not found", 0)
end

local function find(items, label)
  for _, e in ipairs(items) do if label_of(e) == label then return e end end
  error({ input = label .. ": not available now" })
end

-- The player row the mod puts on top of a page when there's more than one player (the app has its own Player row).
local function is_target_row(e)
  return e.step and not e.activate and label_of(e):find("^Player: <")
end

local function press(id, label, fn)
  queue[#queue + 1] = { id = id, label = label, fn = fn }
end

-- Update callbacks: presses before the mod's own update (which runs its later() actions), the messages after it.
-- At most one reply-bearing action runs per update so two actions in one frame cannot overwrite cm.menu.msg.
local function run_queue()
  in_run = true
  local q, rest, sent = queue, {}, false
  queue = rest
  for _, p in ipairs(q) do
    if p.id and sent then
      rest[#rest + 1] = p
    else
      if p.id then cm.menu.msg = nil; sent = true end
      local ok, err = pcall(p.fn)
      if not ok then
        local h = host()
        if h then h:error(p.id, p.label .. ": " .. tostring(type(err) == "table" and err.input or err)) end
      elseif p.id then
        waiting[#waiting + 1] = p
      end
    end
  end
end

local function send_done()
  local w = waiting
  waiting = {}
  local h = host()
  for _, p in ipairs(w) do
    if h then h:send({ Type = "done", CheatId = p.id, Text = cm.menu.msg or (p.label .. ": done") }) end
  end
end

local function build_rows()
  local rows, used = {}, {}
  local function add(row)
    local id = row.group .. "/" .. row.name
    local unique, n = id, 2
    while used[unique] do unique = id .. "#" .. n; n = n + 1 end
    used[unique] = true
    row.id = unique
    rows[#rows + 1] = row
  end
  local function action(group, label, tip)
    local row = { group = group, name = label, kind = "action", tip = tip }
    row.apply = function() press(row.id, label, function() find(page(group).items, label).activate() end) end
    add(row)
  end

  -- Who the Health, Items, Inventory, Pills and route actions go to (the mod's own player picker).
  add({ group = "Player", name = "Player", kind = "list", verbs = { "Pick" },
    tip = "Who the health, item, inventory, pill and route actions go to (with more than one player).",
    entries = function()
      local lines = {}
      for i, t in ipairs(cm.targets()) do lines[i] = i .. "\t" .. t.name end
      return lines
    end,
    apply = function(_, _, key)
      local i = tonumber(key)
      if not i then error({ input = "pick a player first" }) end
      press(nil, "Player", function() cm.sel.target = i end)
    end })

  for _, item in ipairs(cm.rootPage.items) do
    local group = label_of(item):match("^(.-)  >$")
    if group then
      local p = page(group)
      local spawns = 0
      if group == "Inventory" then
        -- Key "<n>:<name>": the n-th thing listed (the same item can be listed once per player).
        local function things()
          local inv = page("Inventory")
          local out = {}
          for _, e in ipairs(inv.items) do
            if e.activate and not is_target_row(e) then out[#out + 1] = e end
          end
          return inv, out
        end
        local row = { group = group, name = group, kind = "list", verbs = { "Remove", "Drop on the floor" } }
        row.entries = function()
            local _, list = things()
            local lines = {}
            for n, e in ipairs(list) do
              local right = e.right and e.right:gsub("^%s+", "") or ""
              lines[n] = n .. ":" .. e.label .. "\t" .. e.label .. (right ~= "" and "  (" .. right .. ")" or "")
            end
            return lines
          end
        row.apply = function(verb, _, key)
            local n, name = tostring(key or ""):match("^(%d+):(.*)$")
            if not n then error({ input = "pick an item first" }) end
            press(row.id, name, function()
              local inv, list = things()
              local e = list[tonumber(n)]
              if not (e and e.label == name) then
                e = nil
                for _, x in ipairs(list) do if x.label == name then e = x break end end
              end
              if not e then error({ input = "not held any more" }) end
              inv.mode = (verb or 0) + 1
              e.activate()
            end)
          end
        add(row)
      else
        for _, e in ipairs(p.items) do
          local label = label_of(e)
          local stat = e.step and label:match("^(.-): < [-+%d.]+ >")
          local cycle = e.step and e.activate and label:match("^(.-): < .* >$")
          local browse = BROWSERS[label:match("^(.-)  >$") or ""]
          if is_target_row(e) or DROPPED[label] then
            -- the app's own rows cover these
          elseif group == "Toggles" then
            local name = label:match("^(.-): %u+$")
            local function is_on()
              for _, x in ipairs(page(group).items) do if label_of(x) == name .. ": ON" then return true end end
              return false
            end
            -- Edge-triggered: a press only when the app switches the row, so the devil/angel pair (each switches the
            -- other off in the mod) doesn't flip back and forth while both are on in the app.
            local wanted = false
            local function set(v)
              press(nil, name, function()
                if is_on() ~= v then find(page(group).items, name .. (v and ": OFF" or ": ON")).activate() end
              end)
            end
            local row = { group = group, name = name, kind = "toggle" }
            row.apply = function() if not wanted then wanted = true; set(true) end end
            row.off = function() wanted = false; set(false) end
            add(row)
          elseif stat then
            local key = stat:lower():gsub(" ", "")
            local function to(v)
              press(nil, stat, function()
                cm.state.stats[key] = v
                for _, x in ipairs(page(group).items) do
                  if x.step and label_of(x):match("^(.-):") == stat then x.step(0) end -- the mod's refresh
                end
              end)
            end
            add({ group = group, name = stat, kind = "number", min = -20, max = 20,
              apply = function(v) to(v) end,
              read = function() return cm.state.stats[key] end,
              off = function() if cm.state.stats[key] ~= 0 then to(0) end end })
          elseif cycle then
            local key, nth = CYCLES[cycle], 1
            if type(key) == "table" then spawns = spawns + 1; key, nth = key[spawns], spawns end
            if not key then error("unknown cycle row " .. cycle, 0) end
            local name = CYCLE_NAMES[key] or cycle
            -- Options by the mod's own selection index (sel[key] = i shows option i in the label); the entry is the
            -- nth cycle row with this label on a fresh page.
            local function options()
              local list, sel, old = {}, cm.sel, cm.sel[key]
              local entry, seen = nil, 0
              for _, x in ipairs(page(group).items) do
                if x.step and x.activate and label_of(x):match("^(.-): <") == cycle then
                  seen = seen + 1
                  if seen == nth then entry = x end
                end
              end
              for i = 1, 100 do
                sel[key] = i
                local ok, l = pcall(label_of, entry)
                if not ok then break end
                list[i] = l:match(": < (.*) >$")
              end
              sel[key] = old
              return list, entry
            end
            local row = { group = group, name = name, kind = "list", verbs = { cycle == "Spawn" and "Spawn" or "Go" } }
            row.entries = function()
              local lines = {}
              for i, o in ipairs((options())) do lines[i] = i .. "\t" .. o end
              return lines
            end
            row.apply = function(_, _, k)
              local i = tonumber(k)
              if not i then error({ input = "pick one first" }) end
              press(row.id, name, function()
                local list, entry = options()
                if not list[i] then error({ input = "not in the list" }) end
                cm.sel[key] = i
                entry.activate()
              end)
            end
            add(row)
          elseif browse then
            -- One list per browser; verbs are its modes ("Enter: < Give >"), keys the game's ids.
            local bp = cm.browserPage(browse)
            local header = bp.items[bp.firstResult - 1]
            local verbs = {}
            for m = 1, 10 do
              bp.mode = m
              local ok, l = pcall(label_of, header)
              if not ok then break end
              verbs[m] = l:match("< (.*) >$")
            end
            local name = label:match("^(.-)  >$")
            local row = { group = group, name = name, kind = "list", verbs = verbs }
            row.entries = function()
              local b = cm.browserPage(browse)
              local lines = {}
              for i = b.firstResult, #b.items do
                local x = b.items[i]
                local id = x.right and x.right:match("#(%d+)$")
                if id then
                  local info = x.right:gsub("%s*#%d+$", "")
                  lines[#lines + 1] = id .. "\t" .. x.label .. (info ~= "" and "  (" .. info .. ")" or "")
                end
              end
              return lines
            end
            row.apply = function(verb, _, key)
              local id = tonumber(key)
              if not id then error({ input = "pick one first" }) end
              press(row.id, name, function()
                local b = cm.browserPage(browse)
                b.mode = (verb or 0) + 1
                for i = b.firstResult, #b.items do
                  local x = b.items[i]
                  if x.right and tonumber(x.right:match("#(%d+)$")) == id then x.activate() return end
                end
                error({ input = "#" .. id .. " is not in the list" })
              end)
            end
            add(row)
          elseif label == "Go to floor  >" then
            -- Keys are the stage command's ids ("4c"); the list follows the run's mode (Greed has its own floors).
            local row = { group = group, name = "Go to floor", kind = "list", verbs = { "Go" } }
            row.entries = function()
              local lines = {}
              for _, x in ipairs(cm.goToFloorPage().items) do lines[#lines + 1] = x.right:sub(7) .. "\t" .. label_of(x) end
              return lines
            end
            row.apply = function(_, _, key)
              if not key then error({ input = "pick a floor first" }) end
              press(row.id, "Go to floor", function()
                for _, x in ipairs(cm.goToFloorPage().items) do
                  if x.right == "stage " .. key then x.activate() return end
                end
                error({ input = "no floor " .. tostring(key) .. " in this mode" })
              end)
            end
            add(row)
          elseif e.activate and not e.step then
            action(group, label, e.right)
          end
        end
        if group == "Stats" then
          add({ group = group, name = "Info", kind = "info", entries = function()
            local lines = {}
            for _, x in ipairs(page(group).items) do if x.step then lines[#lines + 1] = label_of(x) end end
            return lines
          end })
        end
      end
    end
  end
  return rows
end

-- First frame: the callbacks that give frames from then on. The mod is loaded on a frame from one of them (not inside a
-- room load), and the rows are built once a run is going (the pages read the players).
local registered = false
function game.ready()
  if not registered then
    -- After "Lua is resetting!" the first frame comes before the game's enums.lua and main.lua have run.
    local isaac = rawget(G, "Isaac")
    if not (type(rawget(G, "ModCallbacks")) == "table" and type(rawget(G, "CallbackPriority")) == "table"
      and type(isaac) == "table" and type(rawget(isaac, "AddPriorityCallback")) == "function") then return false end
    if rawget(G, "REPENTOGON") then error("REPENTOGON is loaded: start the game without it", 0) end
    if _VERSION ~= "Lua 5.3" then error("unexpected " .. tostring(_VERSION), 0) end
    if rawget(G, "CheatMenuMod") then error("the Cheat Menu mod is on: turn it off in the game's Mods menu", 0) end
    registered = true
    Isaac.AddPriorityCallback(me, ModCallbacks.MC_POST_RENDER, CallbackPriority.DEFAULT, function() callbacks_seen = true end)
    Isaac.AddPriorityCallback(me, ModCallbacks.MC_POST_UPDATE, CallbackPriority.IMPORTANT, function() if cm then run_queue() end end)
    Isaac.AddPriorityCallback(me, ModCallbacks.MC_POST_UPDATE, CallbackPriority.LATE, function()
      callbacks_seen = true
      in_run = true
      if cm then send_done() end
    end)
    Isaac.AddPriorityCallback(me, ModCallbacks.MC_POST_GAME_STARTED, CallbackPriority.IMPORTANT, function()
      in_run = true
      if cm and #queue > 0 then run_queue() end -- clear toggles queued on exit before the mod's run-start callback reads them
    end)
    Isaac.AddPriorityCallback(me, ModCallbacks.MC_PRE_GAME_EXIT, CallbackPriority.DEFAULT, function() in_run = false end)
    return false
  end
  if not callbacks_seen then return false end
  if not cm then
    if rawget(G, "CheatMenuMod") then error("the Cheat Menu mod is on: turn it off in the game's Mods menu", 0) end
    cm = load_mod()
  end
  if not in_run then return false end
  game.rows = build_rows()
  return true
end

function game.version() return "unknown" end -- the scripts carry no game version

-- No online play in the game's Lua API (only ACTION_JOINMULTIPLAYER, a button): the run is always local.
function game.net_mode() return 0 end

function game.in_menu() return not in_run end

return game
