-- Bridge init.lua for the fenv test: answers every line with what this state's globals table holds as `core`.
function trainer_recv(line)
  trainer_send('{"Type":"env","Text":"' .. tostring(rawget(getfenv(0), "core")) .. '"}')
end
