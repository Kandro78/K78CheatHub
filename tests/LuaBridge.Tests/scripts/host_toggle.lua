-- Stub adapter: a toggle that logs every apply and off.
return {
  name = "StubGame",
  version = function() return "1.2" end,
  net_mode = function() return 0 end,
  in_menu = function() return false end,
  rows = {
    { id = "G/T", name = "T", group = "G", kind = "toggle",
      apply = function() trainer_log("[apply]") end,
      off = function() trainer_log("[off]") end },
  },
}
