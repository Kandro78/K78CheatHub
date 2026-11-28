-- Bridge init.lua: the host "starts" on the 30th frame (trainer_ready true from then on); echoes lines like echo.lua.
local n = 0
function trainer_ready() n = n + 1; return n >= 30 end
function trainer_recv(line)
  trainer_log("recv at " .. n .. " " .. line)
  trainer_send(line)
end
