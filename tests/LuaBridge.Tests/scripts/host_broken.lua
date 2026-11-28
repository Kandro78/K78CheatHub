-- Stub adapter: an action that raises, and a toggle that counts ticks.
return {
  name = "StubGame",
  version = function() return "1.2" end,
  net_mode = function() return 0 end,
  in_menu = function() return false end,
  rows = {
    { id = "G/T", name = "T", group = "G", kind = "toggle", apply = function() trainer_log("[tick]") end },
    { id = "G/Boom", name = "Boom", group = "G", kind = "action", apply = function() error("boom") end },
  },
}
