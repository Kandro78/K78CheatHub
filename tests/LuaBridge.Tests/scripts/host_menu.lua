-- Stub adapter: the game is at its menu (no save loaded).
return {
  name = "StubGame",
  version = function() return "1.2" end,
  net_mode = function() return 0 end,
  in_menu = function() return true end,
  rows = {
    { id = "G/Do", name = "Do", group = "G", kind = "action", apply = function() trainer_log("[apply]") end },
  },
}
