-- Shared by the Hades and Hades II adapters: both cheat menus build the same tab tables (Title, rows with Id, Desc,
-- IsOn, Press, RequiresRun), so one function turns them into app rows.
-- rows.build(categories, texts_file, in_run, run_error) -> app rows.
local M = {}

-- The mod's English texts (a clean game has no CheatMenu_* HelpText), one entry per line: Id -> { name, desc }.
function M.read_texts(path)
  local texts = {}
  local f = io and io.open(path, "rb") -- without io the rows keep the text ids as names
  if not f then return texts end
  local s = f:read("*a")
  f:close()
  for line in s:gmatch("[^\n]+") do
    local id = line:match('Id = "([^"]+)"')
    if id then texts[id] = { name = line:match('DisplayName = "([^"]*)"'), desc = line:match('Description = "([^"]*)"') } end
  end
  return texts
end

-- Drops the game's inline format tokens ("+10 {!Icons.ReRoll} Change of Fate").
local function plain(s)
  return (s:gsub("%s*{[^}]*}", ""):gsub("^%s+", ""))
end

function M.build(categories, texts_file, in_run, run_error)
  local texts = M.read_texts(texts_file)
  local function name_of(id)
    if texts[id] and texts[id].name then return plain(texts[id].name) end
    local ok, s = pcall(GetDisplayName, { Text = id }) -- the game's own term, in the game's language
    if ok and type(s) == "string" and s ~= "" then return plain(s) end
    return id
  end
  local function desc_of(id) return texts[id] and texts[id].desc end

  local rows, used = {}, {}
  for _, tab in ipairs(categories) do
    local group = name_of(tab.Title)
    for _, item in ipairs(tab) do
      local label = name_of(item.Id)
      local id = group .. "/" .. label
      local unique, n = id, 2
      while used[unique] do unique = id .. "#" .. n; n = n + 1 end
      used[unique] = true
      local row = { id = unique, name = label, group = group, tip = desc_of(item.Desc or item.Id) }
      if item.IsOn and tab.Title ~= "CheatMenu_TabUnlocks" then
        -- Olympians: the mod's checkmark means "may offer Boons", so the app's toggle (off by default) bans the god.
        local want = tab.Title ~= "CheatMenu_TabGodPool"
        row.kind = "toggle"
        if not want then row.tip = "On: this Olympian offers no Boons. " .. (row.tip or "") end
        row.apply = function() if item.IsOn() ~= want then item.Press() end end
        row.off = function() if item.IsOn() == want then item.Press() end end
      else
        -- Unlocks too: their IsOn only shows that the one-shot unlock is done.
        row.kind = "action"
        row.apply = function()
          if item.RequiresRun and not in_run() then error({ input = run_error }) end
          item.Press()
          return label .. ": done"
        end
      end
      rows[#rows + 1] = row
    end
  end
  return rows
end

return M
