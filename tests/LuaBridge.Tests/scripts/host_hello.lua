-- Stub adapter: one toggle, one action.
return {
  name = "StubGame",
  version = function() return "1.2" end,
  net_mode = function() return 0 end,
  in_menu = function() return false end,
  rows = {
    { id = "G/Fly", name = "Fly", group = "G", kind = "toggle", apply = function() end, off = function() end },
    { id = "G/Do", name = "Do", group = "G", kind = "action", apply = function() return "ok" end },
  },
}
