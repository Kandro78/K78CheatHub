-- LuaTarget script: a strict.lua-style _G: reading an undefined global or creating a new one raises.
function frame() end
setmetatable(_G, {
  __index = function(_, k) error("undefined global " .. tostring(k), 2) end,
  __newindex = function(_, k) error("new global " .. tostring(k), 2) end,
})
