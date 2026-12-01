-- LuaTarget script: the frame function lives in an environment of its own that holds `core`; the thread's globals do not
-- (as Total War: WARHAMMER III after a campaign load).
local env = setmetatable({ core = true }, { __index = _G })
function frame() end
setfenv(frame, env)
