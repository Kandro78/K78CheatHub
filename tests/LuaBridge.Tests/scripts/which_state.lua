-- Bridge init.lua: answers every line with the number the bridge gave this state, and logs each tick with it.
function trainer_recv(line) trainer_send('{"Type":"from","Text":"' .. tostring(TRAINER_GEN) .. '"}') end
function trainer_tick() trainer_log("tick of " .. tostring(TRAINER_GEN)) end
