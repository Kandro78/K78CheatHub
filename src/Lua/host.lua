-- Shared host for the Lua games: port of src/Games/Common/Host.cs and Guard.Evaluate.
-- Host.new(game, json) -> host with host:recv(line) and host:tick(); the bridge's globals do the I/O.
-- The adapter's `game` table is described in docs of the Lua family plan (name, version, net_mode, in_menu,
-- items, rows, optional extra). A row's apply may raise error({ input = "text" }) for bad input: that is
-- reported as an error and the row stays usable (Host.cs: ArgumentException/FormatException on actions);
-- any other raise marks the row Broken. Only the 5.1/5.2/5.3 common subset is used here.

local Host = {}
Host.__index = Host

local KIND = { toggle = 0, number = 1, action = 2, list = 3, info = 4 }
local NOT_RUNNING = "load a save first"

-- Guard.Evaluate
function Host.evaluate(net_mode, in_menu)
  if net_mode ~= 0 then return "Multiplayer" end
  if in_menu then return "TitleScreen" end
  return "Running"
end

local function message_of(err)
  if type(err) == "table" then return tostring(err.input or err.message or err) end
  return tostring(err)
end

function Host.new(game, json)
  local self = setmetatable({}, Host)
  self.game, self.json = game, json
  self.list, self.byId = {}, {}
  self.pending = {}  -- number rows set since their last Apply
  self.applied = {}  -- toggles that have had Apply since their last Off
  self.held = {}     -- hotkeys down on the last tick
  self.hotkeys = {}
  self.connected = false
  self.last_state = nil
  for _, r in ipairs(game.rows or {}) do
    local kind = KIND[r.kind]
    assert(kind ~= nil, "row " .. tostring(r.id) .. ": unknown kind " .. tostring(r.kind))
    assert(self.byId[r.id] == nil, "duplicate row id " .. tostring(r.id))
    local info = { Id = r.id, Name = r.name, Group = r.group, Kind = kind, Value = r.default or 0,
      Min = r.min, Max = r.max, Options = r.options, ArgsHint = r.args_hint, Default = r.default,
      Verbs = r.verbs, ListParent = r.list_parent, Tip = r.tip }
    if kind == 0 then info.Min, info.Max = 0, 1; if info.Value ~= 0 then self.applied[r.id] = true end end
    local e = { row = r, info = info }
    self.list[#self.list + 1] = e
    self.byId[r.id] = e
  end
  return self
end

function Host:send(m)
  local ok, s = pcall(self.json.encode, m)
  if ok then trainer_send(s) else trainer_log("encode failed: " .. tostring(s)) end
end

function Host:error(id, text) self:send({ Type = "error", CheatId = id, Text = text }) end

function Host:infos()
  local t = {}
  for i, e in ipairs(self.list) do t[i] = e.info end
  return t
end

function Host:send_state() self:send({ Type = "state", Cheats = self:infos() }) end

function Host:state()
  local ok, net, menu = pcall(function() return self.game.net_mode(), self.game.in_menu() end)
  if not ok then return "TitleScreen" end -- can't tell: don't touch the game
  return Host.evaluate(net, menu)
end

-- A row that raises is marked broken instead of taking the game down.
function Host:brk(e, err)
  local msg = message_of(err)
  e.info.Broken, e.info.Error = true, msg
  if e.info.Kind == 0 then e.info.Value = 0 end
  self.applied[e.info.Id] = nil
  self:error(e.info.Id, msg)
  self:send_state()
end

function Host:run(e, value, args, key)
  if not e.row.apply then return end
  local ok, res = pcall(e.row.apply, value, args, key)
  if ok then
    if res ~= nil then self:send({ Type = "done", CheatId = e.info.Id, Text = tostring(res) }) end
  elseif type(res) == "table" and res.input and (e.info.Kind == 2 or e.info.Kind == 3) then
    self:error(e.info.Id, tostring(res.input))
  else
    self:brk(e, res)
  end
end

function Host:off(e)
  if not e.row.off then return end
  local ok, err = pcall(e.row.off)
  if not ok then self:brk(e, err) end
end

function Host:switch_off_applied()
  for id in pairs(self.applied) do self:off(self.byId[id]) end
  self.applied = {}
end

-- On entering a world (or a new client connecting in one): show the game's own values. Only reads.
function Host:report_game_values()
  for _, e in ipairs(self.list) do
    if not e.info.Broken and e.row.read and not (e.info.Kind == 0 and e.info.Value ~= 0) then
      local ok, v = pcall(e.row.read)
      if not ok then self:brk(e, v) elseif type(v) == "number" then self:set_value(e, v) end
    end
  end
  self:send_state()
end

-- CheatTable.Set: NaN and infinity are refused, the value is clamped to Min..Max when the row has them.
function Host:set_value(e, v)
  if type(v) ~= "number" or v ~= v or v == 1/0 or v == -1/0 or e.info.Broken then return false end
  if e.info.Min and v < e.info.Min then v = e.info.Min end
  if e.info.Max and v > e.info.Max then v = e.info.Max end
  e.info.Value = v
  return true
end

function Host:set(id, value)
  local e = self.byId[id]
  if not e or not self:set_value(e, value) then self:error(id, "unknown or broken cheat") return end
  if e.info.Kind == 1 then self.pending[id] = true end
  if e.info.Kind == 0 and e.info.Value == 0 and self.applied[id] then
    self.applied[id] = nil
    self:off(e)
  end
  self:send_state()
end

function Host:entries(e, parent_key)
  local ok, res = pcall(e.row.entries, parent_key)
  if ok and type(res) == "table" then return res end
  if not ok then self:error(e.info.Id, message_of(res)) end
  return {}
end

function Host:handle(m, state)
  local t = m.Type
  if t == "connected" then
    local ok, v = pcall(self.game.version)
    local items = nil
    if self.game.items then
      local iok, r = pcall(self.game.items)
      if iok then items = r end
    end
    self:send({ Type = "hello", Game = self.game.name, Version = ok and tostring(v) or "?", Cheats = self:infos(), Items = items })
    self.last_state = nil -- resend the paused state to the new client
    self.connected = true
  elseif t == "disconnected" then
    self.connected = false
    for _, e in ipairs(self.list) do if e.info.Kind == 0 then e.info.Value = 0 end end
    self:switch_off_applied()
    self.pending = {}
    for _, e in ipairs(self.list) do if e.info.Kind ~= 0 then self:off(e) end end -- continuous numbers and stateful actions back to normal
  elseif t == "hotkeys" then
    self.hotkeys = type(m.Hotkeys) == "table" and m.Hotkeys or {}
  elseif t == "set" then
    self:set(m.CheatId or "", m.Value or 0)
  elseif t == "action" then
    local e = m.CheatId and self.byId[m.CheatId]
    if not e or e.info.Broken or (e.info.Kind ~= 2 and e.info.Kind ~= 3) then
      self:error(m.CheatId, "unknown or broken action")
    elseif state ~= "Running" then
      self:error(m.CheatId, NOT_RUNNING)
    else
      self:run(e, m.Value or 0, m.Text, m.Key)
      self:report_game_values() -- actions change numbers the app shows
    end
  elseif t == "list" then
    local e = m.CheatId and self.byId[m.CheatId]
    if e and e.row.entries then
      self:send({ Type = "list", CheatId = m.CheatId, Items = state == "Running" and self:entries(e, m.Key) or {} })
    end
  elseif self.game.extra then
    local ok, reply = pcall(self.game.extra, m)
    if not ok then self:error(nil, tostring(t) .. ": " .. message_of(reply))
    elseif reply ~= nil then self:send(reply) end
  end
end

function Host:recv(line)
  local ok, m = pcall(self.json.decode, line)
  if not ok or type(m) ~= "table" then trainer_log("bad message: " .. tostring(m)) return end
  local hok, err = pcall(self.handle, self, m, self:state())
  if not hok then
    trainer_log("handle " .. tostring(m.Type) .. ": " .. message_of(err))
    self:error(m.CheatId, message_of(err))
  end
end

function Host:poll_hotkeys(state)
  for id, name in pairs(self.hotkeys) do
    if not trainer_keydown(name) then
      self.held[id] = nil
    elseif not self.held[id] then
      self.held[id] = true
      local e = self.byId[id]
      if e then -- a hotkey for a cheat this game doesn't have is ignored
        if e.info.Kind == 0 then self:set(id, e.info.Value == 0 and 1 or 0)
        elseif e.info.Kind == 2 and state == "Running" and not e.info.Broken then self:run(e, 0, nil) end
      end
    end
  end
end

function Host:tick()
  local state = self:state()
  if state ~= self.last_state then
    if state ~= "Running" then self:switch_off_applied() end
    self.last_state = state
    self:send({ Type = "paused", Text = state })
    if state == "Running" then self:report_game_values() end
  end

  self:poll_hotkeys(state)
  if state ~= "Running" then return end

  local ids = {}
  for id in pairs(self.pending) do ids[#ids + 1] = id end
  self.pending = {}
  for _, id in ipairs(ids) do -- its read on entering Running may have broken it meanwhile
    local e = self.byId[id]
    if not e.info.Broken then self:run(e, e.info.Value, nil) end
  end

  for _, e in ipairs(self.list) do
    if e.info.Kind == 0 and e.info.Value ~= 0 and not e.info.Broken then
      self:run(e, 1, nil)
      if not e.info.Broken then self.applied[e.info.Id] = true end
    end
  end
end

return Host
