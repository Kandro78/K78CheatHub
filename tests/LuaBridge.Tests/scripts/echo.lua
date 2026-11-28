-- Bridge init.lua for the echo tests: logs and sends back every line the bridge hands over.
function trainer_recv(line)
  trainer_log("recv " .. line)
  trainer_send(line)
end
