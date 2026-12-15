-- Total War: WARHAMMER III adapter: runs the TWW3 Cheat Menu's own scripts (lua\mod\, copied from the mod's repo at build
-- time) and turns the tabs of the current game mode into app rows. Lua 5.1 only (getfenv/setfenv).
-- The game runs each mode (frontend, campaign, battle) in its own script environment: a thread with its own globals
-- table whose metatable falls back to the shared one, so `_G` is not that table; getfenv(0) is. A new environment
-- (every campaign load, every battle, back to the map) gets init.lua again from the bridge, and this adapter starts over.
-- The mod's code runs in a private environment P (falls back to the game's): its io is a stand-in that opens nothing,
-- so it never reads or writes cheatmenu_settings.txt, cheatmenu_log.txt or data\language.txt (texts stay English), and
-- its menu listeners (F8, clicks, rebuild, search) are not registered: the menu never opens.
local G = getfenv(0)
local MOD = TRAINER_DIR .. "lua\\mod\\"
local dofile_ = trainer_dofile
-- kandro_cheat_menu_items.lua is made by the mod's tools\build.py from the game's db (item, resource and Regiment of
-- Renown keys); without it the Items list is empty and every resource with a name is shown.
local FILES = { "kandro_cheat_menu_lang.lua", "kandro_cheat_menu_lang_eu.lua", "kandro_cheat_menu_lang_asia.lua",
  "kandro_cheat_menu_items.lua", "kandro_cheat_menu_main.lua" }
local OPTIONAL = { ["kandro_cheat_menu_items.lua"] = true }
local UI_LISTENERS = { kcm_shortcut = true, kcm_click = true, kcm_rebuild = true, kcm_search_poll = true, kcm_status_clear = true }
-- Dropped rows (by their tooltip key): the debug log switch and the resources dump only write cheatmenu_log.txt in the
-- game folder, the Lua console button opens a game window and needs the mod's panel, and Reset all cheats would be undone
-- by the app, which keeps its toggles on until they are switched off there.
local DROPPED = { dbg_logging_tip = true, dbg_console_tip = true, dbg_resources_tip = true, dbg_reset_tip = true }
-- The mod's answers that mean "nothing done": reported as errors, the row stays usable.
local REFUSALS = { "select_char", "select_settlement", "select_faction", "own_faction", "no_army", "kill_own", "res_failed",
  "s_raze_ruins", "s_rebel_failed", "tp_failed", "bal_slot_empty", "bal_slot_need_change" }
-- As the mod's Items tab since 1.0.3: Regiments of Renown have their own tab.
local ITEM_GROUPS = { "banner", "weapon", "armour", "talisman", "enchanted", "arcane", "follower" }

local NO_IO = { open = function() return nil, "no file access from the trainer" end }

local function find_upvalue(fn, name)
  local i = 1
  while true do
    local n, v = debug.getupvalue(fn, i)
    if n == nil then return nil end
    if n == name then return v end
    i = i + 1
  end
end

-- Without kandro_cheat_menu.pack, the mod's custom bundle keys do not exist in db.pack; point them at unused vanilla
-- dummy bundles (faction, region and character targets, 0 effects and 0 script references in db.pack).
local VANILLA_BUNDLES = {
  kcm_cheat_menu_bundle = "wh2_dlc14_bundle_dust_cooldown_dummy",
  kcm_cheat_menu_production = "wh_main_bundle_dummy_region",
  kcm_cheat_menu_xp = "wh_main_bundle_dummy_character",
  kcm_cheat_menu_ai = "wh2_dlc15_food_ingredient_unlock_10_dummy",
}

local function patch_bundles(root)
  local seen = {}
  local function walk(x)
    if seen[x] then return end
    local t = type(x)
    if t == "table" then
      seen[x] = true
      for k, v in pairs(x) do walk(k); walk(v) end
    elseif t == "function" then
      seen[x] = true
      local i = 1
      while true do
        local n, v = debug.getupvalue(x, i)
        if n == nil then break end
        if type(v) == "string" and VANILLA_BUNDLES[v] then
          debug.setupvalue(x, i, VANILLA_BUNDLES[v])
        else
          walk(v)
        end
        i = i + 1
      end
    end
  end
  walk(root)
end

-- Runs the mod's files in P. Returns P and the mod's KCM table (a local of its main file, reached through the upvalues of
-- its F8 handler, which is kept here and never registered).
local function load_mod(core)
  local P = setmetatable({ io = NO_IO }, { __index = G })
  local kept = {}
  local wrap
  wrap = setmetatable({}, { __index = function(_, k)
    local v = core[k]
    if type(v) ~= "function" then return v end
    return function(self, ...) if self == wrap then self = core end return v(self, ...) end
  end })
  rawset(wrap, "add_listener", function(_, name, event, cond, fn, persistent)
    if UI_LISTENERS[name] then kept[name] = fn return end
    return core:add_listener(name, event, cond, fn, persistent)
  end)
  rawset(P, "core", wrap)
  -- A chunk takes the running thread's globals as its environment, so the files are loaded while that is P.
  local ok, err = pcall(function()
    setfenv(0, P)
    for _, f in ipairs(FILES) do
      local fok, ferr = pcall(dofile_, MOD .. f)
      if not fok and not OPTIONAL[f] then error(ferr, 0) end
    end
  end)
  setfenv(0, G)
  rawset(P, "core", nil)
  if not ok then error(err, 0) end
  local KCM = kept.kcm_shortcut and find_upvalue(kept.kcm_shortcut, "KCM")
  if type(KCM) ~= "table" then error("KCM not found in the mod's F8 handler", 0) end
  local shared = rawget(_G, "_k78_tww3_settings")
  if type(shared) ~= "table" then shared = {}; rawset(_G, "_k78_tww3_settings", shared) end
  for k, v in pairs(shared) do KCM.settings[k] = v end
  KCM.settings = shared
  patch_bundles(KCM)
  if KCM.reload_settings then KCM.reload_settings() end
  return P, KCM
end

-- Ids are ASCII (non-ASCII bytes as %XX): the game's string.sub/len are its own (engine closures, the originals are kept
-- as string.sub_lua etc.), so the JSON decoder only gets ASCII lines back from the app. Names stay as they are.
local function ascii(s)
  return (s:gsub("[\128-\255]", function(c) return string.format("%%%02X", string.byte(c)) end))
end

local function build_rows(P, KCM, core)
  local en = P.kcm_texts and P.kcm_texts.en or {}
  local refusal = {}
  for _, k in ipairs(REFUSALS) do if en[k] then refusal[en[k]] = true end end

  local function run(fn, label)
    local ok, res = pcall(fn)
    if not ok then error({ input = label .. ": " .. tostring(res) }) end
    if type(res) == "string" and refusal[res] then error({ input = res }) end
    if type(res) == "string" and res ~= "" and res ~= en.done then return res end
    return label .. ": done"
  end

  -- The mod's toggles flip their state; the key is in the tooltip key (camp_toggle "t_<key>_tip", battle_toggle "b_<key>_tip").
  local function state_of(tip)
    local key = tip and tip:match("^t_(.+)_tip$")
    if key then return function() return KCM.camp and KCM.camp[key] == true end end
    key = tip and tip:match("^b_(.+)_tip$")
    if key then return function() return KCM.settings[key] == true end end
  end

  local tabs = core:is_battle() and KCM.battle_tabs or core:is_campaign() and KCM.campaign_tabs or KCM.frontend_tabs
  local rows, used = {}, {}
  local function add(row)
    local id = row.group .. "/" .. ascii(row.name)
    local unique, n = id, 2
    while used[unique] do unique = id .. "#" .. n; n = n + 1 end
    used[unique] = true
    row.id = unique
    rows[#rows + 1] = row
  end

  -- The game's script interfaces (faction, character, region objects) go stale after their tick, and the mod's item
  -- closures capture them (the Faction tab's `local f = local_faction()`), so each press asks the tab for its items
  -- again, as the mod does on every open and click; the list read at start gives only names and ids.
  local function fresh(tab, i, label)
    local list = tab.items()
    local it = list[i]
    if not (it and it[1] == label) then
      it = nil
      for _, x in ipairs(list) do if x[1] == label then it = x break end end
    end
    if not (it and type(it[2]) == "function") then error({ input = label .. ": not available now" }) end
    return it[2]
  end

  for _, tab in ipairs(tabs) do
    local group = en[tab.key] or tab.key
    -- The tab's info line (treasury, the selection a row acts on), read fresh like the mod's panel. Debug's line is left
    -- out: it names the mod's log file and language, which the trainer does not use.
    if tab.info and tab.key ~= "tab_debug" then
      add({ group = group, name = "Info", kind = "info", entries = function()
        local lines = {}
        local clean = tostring(tab.info()):gsub("%[%[/?col:?[^%]]*%]%]", "")
        for l in clean:gmatch("[^\n]+") do lines[#lines + 1] = l end
        return lines
      end })
    end
    if tab.key == "tab_balance" and type(KCM.balance_defs) == "table" then
      add({ group = group, name = en.bal_cat_presets or "Presets", kind = "list", verbs = { "Apply" }, tip = en.info_bal_vanilla,
        entries = function()
          local lines = {}
          for _, p in ipairs(KCM.balance_presets or {}) do
            local lbl = en[p.key] or p.id
            lines[#lines + 1] = p.id .. "\t" .. lbl
          end
          return lines
        end,
        apply = function(_, _, key)
          if not key then error({ input = "pick a preset first" }) end
          for _, p in ipairs(KCM.balance_presets or {}) do
            if p.id == key then
              local lbl = en[p.key] or p.id
              return run(function() return KCM.apply_preset(p.values, lbl) end, lbl)
            end
          end
          error({ input = "unknown preset" })
        end })
      add({ group = group, name = en.bal_reset_all or "Reset balance", kind = "action", tip = en.bal_reset_all_tip,
        apply = function() return run(function() return KCM.reset_balance() end, en.bal_reset_all or "Reset balance") end })
      for _, d in ipairs(KCM.balance_defs) do
        local nm = en[d.key] or d.id
        add({ group = group, name = nm, kind = "number", min = d.min, max = d.max, default = 0, tip = en[d.key .. "_tip"],
          read = function() return (KCM.bal and KCM.bal[d.id]) or 0 end,
          apply = function(v) return run(function() return KCM.set_balance(d.id, v) end, nm) end,
          off = function() if KCM.bal and KCM.bal[d.id] then KCM.set_balance(d.id, 0) end end })
      end
    elseif tab.key == "tab_items" then
      -- One list of every category (the app's filter box for the mod's search); key "<group>:<index in that group>".
      local function list(g)
        KCM.item_group, KCM.item_filter = g, nil
        local out = {}
        for i, it in ipairs(tab.items()) do if it[1] ~= en.nothing_found then out[i] = it end end
        return out
      end
      add({ group = group, name = group, kind = "list", verbs = { "Give" }, tip = en.info_items_pool,
        entries = function()
          local lines = {}
          for _, g in ipairs(ITEM_GROUPS) do
            for i, it in ipairs(list(g)) do lines[#lines + 1] = g .. ":" .. i .. "\t" .. it[1] .. "  (" .. (en["i_" .. g] or g) .. ")" end
          end
          return lines
        end,
        apply = function(_, _, key)
          local g, i = tostring(key or ""):match("^(%w+):(%d+)$")
          if not g then error({ input = "pick an item first" }) end
          local it = list(g)[tonumber(i)]
          if not it then error({ input = "the list changed, pick the item again" }) end
          return run(it[2], it[1])
        end })
    elseif tab.key == "tab_ror" then
      -- The mod's two page buttons (your race / all races) as one switch, its regiments as one list keyed by name; a
      -- race without its own list shows all, as in the mod.
      add({ group = group, name = en.ror_all or "All races", kind = "toggle",
        apply = function() KCM.ror_all = true end, off = function() KCM.ror_all = false end })
      add({ group = group, name = group, kind = "list", verbs = { "Add" }, tip = en.unit_tip,
        entries = function()
          local lines = {}
          for _, it in ipairs(tab.items()) do lines[#lines + 1] = ascii(it.title or it[1]) .. "\t" .. (it.title or it[1]) end
          return lines
        end,
        apply = function(_, _, key)
          if not key then error({ input = "pick a regiment first" }) end
          for _, it in ipairs(tab.items()) do
            if ascii(it.title or it[1]) == key then return run(it[2], it.title or it[1]) end
          end
          error({ input = "the list changed, pick the regiment again" })
        end })
    elseif tab.key == "tab_units" then
      -- The mod's Units tab (1.0.7) steps through the races with page buttons; here one list of every race's units, key
      -- "<race code>:<index>", labelled with the race (the game's subculture name), as the Items list does with groups.
      local function races()
        local out = {}
        for code in pairs(P.kcm_units or {}) do out[#out + 1] = code end
        table.sort(out)
        return out
      end
      local function units(code)
        local keep, keep_mode, keep_f = KCM.unit_race, KCM.unit_mode, KCM.unit_filter
        KCM.unit_race, KCM.unit_mode, KCM.unit_filter = code, "units", nil
        local ok, list = pcall(tab.items)
        KCM.unit_race, KCM.unit_mode, KCM.unit_filter = keep, keep_mode, keep_f
        local out = {}
        if ok then for i, it in ipairs(list) do if it[1] ~= en.nothing_found and type(it[2]) == "function" then out[i] = it end end end
        return out
      end
      local function race_name(code)
        local sc = P.kcm_unit_races and P.kcm_unit_races[code]
        local s = sc and P.common and P.common.get_localised_string("cultures_subcultures_name_" .. sc) or ""
        return s ~= "" and s or code
      end
      add({ group = group, name = group, kind = "list", verbs = { "Add" }, tip = en.units_tip,
        entries = function()
          local lines = {}
          for _, code in ipairs(races()) do
            local rn = race_name(code)
            local list = units(code)
            for i = 1, table.maxn(list) do
              local it = list[i]
              if it then lines[#lines + 1] = code .. ":" .. i .. "\t" .. (it.title or it[1]) .. "  (" .. rn .. ")" end
            end
          end
          return lines
        end,
        apply = function(_, _, key)
          local code, i = tostring(key or ""):match("^(%w+):(%d+)$")
          if not code then error({ input = "pick a unit first" }) end
          local it = units(code)[tonumber(i)]
          if not it then error({ input = "the list changed, pick the unit again" }) end
          return run(it[2], it.title or it[1])
        end })
      if KCM.give_hero_list and KCM.legendary_hero_list then
        add({ group = group, name = en.u_heroes or "Heroes", kind = "list", verbs = { "Add" }, tip = en.lhero_tip or en.hero_tip,
          entries = function()
            local lines = {}
            for i, h in ipairs(KCM.give_hero_list()) do lines[#lines + 1] = "h:" .. i .. "\t" .. h.name end
            for i, lh in ipairs(KCM.legendary_hero_list()) do lines[#lines + 1] = "lh:" .. i .. "\t" .. lh.name .. "  (" .. (en.u_lheroes or "Legendary") .. ")" end
            return lines
          end,
          apply = function(_, _, key)
            local kind, idx = tostring(key or ""):match("^(l?h):(%d+)$")
            if not kind then error({ input = "pick a hero first" }) end
            if kind == "h" then
              local h = KCM.give_hero_list()[tonumber(idx)]
              if not h then error({ input = "the list changed, pick the hero again" }) end
              return run(function() return KCM.give_hero(h) end, h.name)
            else
              local lh = KCM.legendary_hero_list()[tonumber(idx)]
              if not lh then error({ input = "the list changed, pick the hero again" }) end
              return run(function() return KCM.give_legendary_hero(lh) end, lh.name)
            end
          end })
      end
    else
      for i, it in ipairs(tab.items()) do
        local label, fn, tip = it[1], it[2], it.tip
        local function now() return fresh(tab, i, label)() end
        if not DROPPED[tip] and label ~= en.no_resources and type(fn) == "function" then
          local row = { group = group, name = label, tip = tip and en[tip] }
          local on = it.on ~= nil and state_of(tip)
          if on then
            row.kind = "toggle"
            row.default = on() and 1 or 0
            -- A failing apply (e.g. no units yet in a battle) is logged; the mod's state is already flipped by then.
            local function press()
              local ok, err = pcall(now)
              if not ok then trainer_log(label .. ": " .. tostring(err)) end
            end
            row.apply = function() if not on() then press() end end
            row.off = function() if on() then press() end end
          else
            row.kind = "action"
            row.apply = function() return run(now, label) end
          end
          add(row)
        end
      end
    end
  end
  return rows
end

local game = { name = "Total War WARHAMMER III", rows = {} } -- as the app entry and its games folder (no ":")

-- The mode's libraries are loaded (lib_header: core, then cm or bm, then the mod loader). In a campaign the mods load on
-- NewSession, before the first tick sets game_is_running.
-- Why this script environment is not served yet, once per reason in bridge.log (a campaign that never reports its rows
-- shows its reason there).
local waited
local function wait(reason)
  if reason ~= waited then waited = reason; pcall(trainer_log, "not ready: " .. reason) end
  return false
end

function game.ready()
  local core = rawget(G, "core")
  if type(core) ~= "table" then return wait("no core in this environment") end
  if core:is_campaign() then
    local cm = rawget(G, "cm")
    if not cm then return wait("campaign without cm") end
    if not cm:is_game_running() then return wait("campaign: cm:is_game_running() is false") end
  elseif core:is_battle() then
    if not rawget(G, "bm") then return wait("battle without bm") end
  elseif not core:is_frontend() then
    return wait("neither campaign, battle nor frontend")
  end
  -- The mod's pack is on (the game's mod loader marks each file it runs): a second copy would run every listener twice.
  if package.loaded.kandro_cheat_menu_main then error("the Cheat Menu pack is on (kandro_cheat_menu.pack): turn it off in the launcher's mod manager", 0) end
  local P, KCM = load_mod(core)
  game.rows = build_rows(P, KCM, core)
  -- The bridge's frames are the game's Lua calls (events); a real timer (UI time, runs in every mode and while a battle is
  -- paused) adds one every 100 ms.
  pcall(function() real_timer.register_repeating("trainer_tick", 100) end)
  return true
end

function game.version() return "unknown" end -- the scripts carry no game version

-- The game's own multiplayer flags: cm:is_multiplayer() (model:is_multiplayer()) and bm:is_multiplayer() (the battle
-- interface, used by the game's battle scripts).
function game.net_mode()
  local core = rawget(G, "core")
  if core:is_campaign() then return rawget(G, "cm"):is_multiplayer() and 1 or 0 end
  if core:is_battle() then return rawget(G, "bm"):is_multiplayer() and 1 or 0 end
  return 0
end

function game.in_menu()
  local core = rawget(G, "core")
  return core:is_campaign() and not rawget(G, "cm"):is_game_running()
end

return game
