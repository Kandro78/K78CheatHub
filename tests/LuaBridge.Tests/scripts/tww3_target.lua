-- LuaTarget script: a TWW3 campaign script environment. As in the game (a thread with setfenv), the running thread gets
-- its own globals table that falls back to the shared one, so _G is NOT where the game's globals (and the bridge's) live.
-- The campaign starts running (cm:is_game_running) at frame 3. Variants set TWW3_MP or TWW3_PACK_ON before running this.
-- Prints what the test reads back; io.open in the game's environment prints, so the test sees any file access.
local env = setmetatable({}, { __index = _G })
setfenv(0, env)
setfenv(1, env)

-- print through the shared io with a flush: lua51.dll (LuaJIT) keeps its own C runtime buffer, which LuaTarget never flushes
local function print(s) _G.io.write(s, "\n"); _G.io.flush() end
local frames = 0
local treasury = 5000
local listeners = {}

-- The game's math has no huge (in-game 2026-11-28: json.lua's encode failed on it and no hello ever came).
_G.math.huge = nil

io = setmetatable({ open = function(name, mode) print("io.open " .. tostring(name) .. " " .. tostring(mode)); return nil end }, { __index = _G.io })
function out() end

local function list(t)
  return { num_items = function() return #t end, item_at = function(_, i) return t[i + 1] end }
end
local function resource(key) return { key = function() return key end, value = function() return 0 end, is_null_interface = function() return false end } end
-- As in the game, a faction interface is only valid in the tick that handed it out: a later call raises.
local faction_methods
local function make_faction(tick)
  local f = {}
  for k, fn in pairs(faction_methods) do
    f[k] = function(...) if tick ~= frames then error("stale interface: faction:" .. k .. "()") end return fn(...) end
  end
  return f
end
faction_methods = {
  name = function() return "wh3_main_kho_khorne" end,
  culture = function() return "wh3_main_kho_khorne" end,
  subculture = function() return "wh3_main_sc_kho_khorne" end, -- the mod's own-RoR list (1.x, kcm_ror_sc)
  treasury = function() return treasury end,
  pooled_resource_manager = function()
    return { resources = function() return list({ resource("wh3_main_kho_skulls"), resource("hidden_thing") }) end,
      resource = function(_, key) return resource(key) end }
  end,
  character_list = function() return list({}) end,
  region_list = function() return list({}) end,
  military_force_list = function() return list({}) end,
  ancillary_exists = function() return false end,
}

common = {
  get_localised_string = function(key)
    local names = {
      pooled_resources_display_name_wh3_main_kho_skulls = "Skulls",
      ancillaries_onscreen_name_anc_axe = "Axe of Khorne",
      ancillaries_onscreen_name_anc_banner = "Bänner",
      land_units_onscreen_name_ror_unit = "Bloodcrushers",
    }
    return names[key] or ""
  end,
}

core = {
  is_campaign = function() return not TWW3_FRONTEND end,
  is_battle = function() return false end,
  is_frontend = function() return TWW3_FRONTEND == true end,
  add_listener = function(_, name) listeners[#listeners + 1] = name end,
  remove_listener = function() end,
}

cm = not TWW3_FRONTEND and {
  is_game_running = function() return frames >= 3 end,
  is_multiplayer = function() return TWW3_MP == true end,
  get_local_faction = function() return make_faction(frames) end,
  get_local_faction_name = function() return "wh3_main_kho_khorne" end,
  add_first_tick_callback = function() end,
  treasury_mod = function(_, name, amount) treasury = treasury + amount; print("treasury " .. treasury) end,
  replenish_action_points = function() end,
  char_lookup_str = function() return "" end,
  show_shroud = function() end,
  remove_effect_bundle = function() end,
  create_new_custom_effect_bundle = function(_, key)
    print("bundle " .. key)
    return { is_null_interface = function() return false end, add_effect = function() end, set_duration = function() end }
  end,
  apply_custom_effect_bundle_to_faction = function() end,
  add_ancillary_to_faction = function(_, f, key) print("ancillary " .. key) end,
} or nil

real_timer = { register_repeating = function(id, ms) print("timer " .. id .. " " .. ms) end, register_singleshot = function() end }

if TWW3_PACK_ON then package.loaded.kandro_cheat_menu_main = true end

function frame()
  frames = frames + 1
  if frames == 5 then print("listeners " .. table.concat(listeners, ",")) end
  if frames == 5 and rawget(_G, "trainer_recv") then print("leaked into _G") end
end
