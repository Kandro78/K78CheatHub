-- Stub adapter: an awkward name, an options array, a list, and a "dump" message that shows what the host stored.
return {
  name = "StubGame",
  version = function() return "1.2" end,
  net_mode = function() return 0 end,
  in_menu = function() return false end,
  rows = {
    { id = "a/b", name = 'say "hi"\nthere', group = "G", kind = "action", options = { "A=1", "B=2" }, apply = function() end },
    { id = "G/L", name = "L", group = "G", kind = "list",
      entries = function(parent) return { tostring(parent) .. "\tOne", "two\tTwo" } end },
  },
  extra = function(m)
    if m.Type == "dump" then return { Type = "echo", Text = TRAINER_HOST.hotkeys["a/b"] } end
  end,
}
