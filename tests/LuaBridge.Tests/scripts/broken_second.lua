-- Bridge init.lua: answers every line with this state's number; in the second state it raises at top level after that,
-- so state 2 has trainer_recv but no trainer_ready, as an init.lua that fails part way.
function trainer_recv(line) trainer_send('{"Type":"from","Text":"' .. tostring(TRAINER_GEN) .. '"}') end
if TRAINER_GEN == "2" then error("init broken in state 2") end
