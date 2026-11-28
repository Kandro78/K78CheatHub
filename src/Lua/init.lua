-- Runs once per Lua state (the bridge runs it again when a game replaces its state): loads the shared host and the
-- game's adapter, then routes the bridge's per-frame calls to the host. An adapter with ready() is started only once
-- ready() says the game's scripts are there (a fresh state may still be loading them). The bridge asks trainer_ready()
-- and hands pipe lines and ticks only to the newest state whose host has started; until then lines wait in its queue.
-- Globals are written raw so a strict _G can't stop it, into the running thread's globals: in a Lua 5.1 game that gives
-- each script environment its own globals table (TWW3: setfenv on a thread), _G is the shared parent table, not those.
local G = getfenv and getfenv(0) or _G
local function get(name) return trainer_dofile(TRAINER_DIR .. "lua\\" .. name) end

-- The files are loaded on the first frame and again on later ones while that fails (a fresh state's first frame can come
-- before the game's own scripts have defined what an adapter reads at load), so trainer_ready always exists and says
-- no until then: a state without it would count as ready and be served without a host.
local json, Host, game, load_error
local function load()
  local ok, err = pcall(function()
    json = get("json.lua")
    Host = get("host.lua")
    game = get("adapter.lua")
  end)
  if ok then return true end
  game = nil
  if tostring(err) ~= load_error then trainer_log("load: " .. tostring(err)) end -- logged once until it changes
  load_error = tostring(err)
  return false
end

local host, failed = nil, false
-- A refusal also goes to a connected app as its status line (it would otherwise show "Connected" and no rows), now
-- and on every later connect: the first send is lost when no app is connected yet.
local function tell_refusal()
  pcall(function() trainer_send(json.encode({ Type = "paused", Text = "Not started: " .. failed })) end)
end
local function refuse(why)
  failed = why; trainer_log(why)
  tell_refusal()
end
local function started()
  if host then return true end
  if failed then return false end
  if not game and not load() then return false end
  if game.ready then -- a raising ready() is not retried: it could have half-loaded the mod's code
    local ok, r = pcall(game.ready)
    if not ok then refuse("adapter: " .. tostring(r)); return false end
    if not r then return false end
  end
  local ok, h = pcall(Host.new, game, json)
  if not ok then refuse("host: " .. tostring(h)); return false end
  host = h
  rawset(G, "TRAINER_HOST", host) -- for the adapters' own debugging
  return true
end

-- "refused": the bridge serves such a state only while no other state is served, so the app hears why.
rawset(G, "trainer_ready", function() if started() then return true end return failed and "refused" or false end)
rawset(G, "trainer_recv", function(line)
  if started() then host:recv(line)
  elseif failed and line == '{"Type":"connected"}' then tell_refusal() end
end)
rawset(G, "trainer_tick", function() if started() then host:tick() end end)
