// The Lua behind the rows added 2026-11-30, ported from the KCD1 and KCD2 Cheat Menus (cheat_menu.lua): only what works
// with the game's own functions, buffs and perks (nothing from the mods' paks). Every chunk that uses it starts with the
// per-game prelude (K2 = true in KCD2) and this library; several literals because MSVC allows 16 KB each.
static const char* const LIB_A = R"lua(
local K = {}
local UNIT = 10 -- money items count tenths of a groschen
local HARM = { '0c903899-fcc9-4cf2-9ee3-1130ac08b0fc', '3e9b2099-d1e5-493d-8fe4-8de9ea9e9e8a', '10fc25ca-c095-44c6-b88b-d54ad58ab0a6',
 '738f8a07-c5fd-4687-9408-34ffb0bcd17e', '34f0885b-7287-4881-907f-f19751a5e831', 'ce3737db-b0a3-459d-8d47-d58695d58be3',
 '37d59205-3782-446d-b32e-89a9f786725d', 'c48e48e2-ae85-4429-9dd6-4fb94c388001', '04218e40-e756-476b-914e-03d67a24e733',
 'aeef8e78-896a-4106-ab2f-62bec1d98378', '8544ebca-1e30-400c-b31c-2a1839f1cab8', '58138b68-0c86-4d5e-8823-417106d08d3c',
 '0514be45-7ace-4c34-9d12-cd3d8c83bae4', '79285ce3-21f3-4aa6-a824-68c42c37732a', '6451a511-4c57-4aff-9e81-c7d9cd02fd2d',
 'b56d79e6-156c-4803-8d91-73a82f01926e', '743b8ca4-6538-4c00-9903-29ab2050c8e8', '3a818f56-ff68-4aa4-bfc0-6437c3e73703',
 'ed10dd29-b177-4d04-a330-3cbe76fe04b2', 'db397470-27c5-4a3a-9717-1b3b5f42377a', '43292c72-7261-44e3-be02-6e0ef355dd6c',
 '35effd0b-b401-43c6-8195-b502d67ebe63', '7a94771c-98bd-445f-bf48-ee24bf235c95', '25bdbc39-c19a-4a11-8c0f-6e16c432846f',
 'b1697366-d4cf-4133-9736-97c3f512f9e6', '03845da1-2125-45dd-a315-cf7dba569e54', '40b35ed9-a09a-47c2-b163-a4019340a52a',
 'f405cbea-2a3f-4363-9e6a-23417e4e2a14', '56f66d97-43c6-45d1-a463-05ec76fac01c', '4c917459-11e2-4741-b626-e82bf9265f82',
 '64dde7b9-fbef-40f9-bf7d-ee8e07449ee7', 'a391974b-b503-49d7-87df-506c314bbaa1' }
-- KCD2's own instant cure buffs (remove_all_posions, remove_drunkness, player_remove_drunkness, remove_injuries, plague_heal)
local CURE_ADD = { 'de68e56a-a74c-4447-874b-487b03c3fc6e', 'e7e0eda4-a76c-49af-aa3e-43ccea14297c', 'e928b585-1391-4cbd-84b2-4ed573263efa',
 '46683e3b-e261-412f-b402-99ee17dda62a', '6fad3c94-e9f0-4c3a-ba09-29299a751b19' }
-- drunk, hangover, overeating, alcoholism levels (both games' tables)
local CURE_REMOVE = { '690ed604-ebe9-448a-b87c-b9d1df82a527', '362c7a34-218d-46dd-a001-f46095cb091a', 'ff92671b-2a82-4def-8d59-51627e0ecfc7',
 '7e252c71-5e41-472c-ad32-f223a664faab', 'e855944d-493e-4a25-b77c-005dcdf503fe', 'cd727cba-0507-4e97-bab9-ae4fe6d55d07',
 '072de769-e653-4191-80e6-8c1fcd207d59', '26ddafa9-42ff-4416-bf7d-2d9aa4075ad0', 'ccc546e2-5a5f-428b-8c79-5d7953218180',
 '529f69fb-3da9-4971-b128-4e4bf8c55fe6', 'aa59e6c0-9233-4aab-8a6f-c1c02bd17924', '57095908-1351-40a3-b8c2-c3f8216b77ad',
 '7f0e2530-abc9-4800-8ae1-5db8a9aa86b1', 'bc182ea1-4123-4bcf-b14d-c4815c752d6e', 'a5a847a2-2d9c-42d6-a130-df96690f2eb1' }
-- KCD2: brand, pillory, beating, monastery; KCD1: jail_recovery and its variants
local PUNISH = { 'bc7ec5a9-e0d5-4c38-a091-7779ca7241f8', '8607dd71-e4b1-4234-a4d3-532c9e2504c1', '1ab50a60-821b-4c19-ace3-c296d73566da',
 '68a05048-1c56-43d3-95fd-75c36125c76a', 'd9711484-b2cd-4982-ac1f-e44a7ce9b548', 'c9a62a45-b044-42a0-969e-1e77be655a5c',
 'b8175a93-aee3-4bd1-9cbe-de691c34cd1b', '0eed0a4f-6aeb-4281-bcad-386c53ed23aa', 'baad8949-178a-48ff-bef4-2ff57b79b28e',
 'ad08caaf-d048-4fb2-a7c3-219a81ad91a5', '13af7b46-8bc3-408b-b1ee-52332078eaf9', 'a221f70c-e87d-4d01-bbed-e98ad939ca40',
 '37a359c2-fbc4-44e9-b92f-c594bac876e8', '7ccf1b35-d40f-4b6d-8e12-b607602ec0d4',
 'b152dbb8-d883-4e67-acba-b89829542e3e', '46769b14-d592-4a7c-a6bc-811e3366affa', '972b0d5a-6fab-4e28-b59c-a3697f7c05c3' }

function K.count(g) local ok, n = pcall(function() return player.inventory:GetCountOfClass(g) end) return ok and tonumber(n) or 0 end
-- KCD1 ignores the stack amount except for money and arrows; KCD2 ignores it for items that don't stack
function K.add(g, n, stacks)
  if not K2 then
    if stacks then player.inventory:AddItem(ItemManager.CreateItem(g, 1, n)) return end
    for _ = 1, n do player.inventory:AddItem(ItemManager.CreateItem(g, 1, 1)) end
    return
  end
  local before = K.count(g)
  if not pcall(function() player.inventory:CreateItem(g, 1, n) end) then player.inventory:AddItem(ItemManager.CreateItem(g, 1, n)) end
  if n > 1 and K.count(g) - before == 1 then for _ = 2, n do pcall(function() player.inventory:CreateItem(g, 1, 1) end) end end
end
-- KCD2's washing spots look for the plain soap only and refuse the Ritterseife (soap_kcd), though the wash screen counts
-- both. The same change and marker as the Cheat Menu's CheatMenu.AllowKnightsSoap, so the two never stack.
function K.knightsSoap()
  local spots = K2 and WaterTubeActionTrigger
  if type(spots) ~= 'table' or type(spots.CanWashWithSoap) ~= 'function' or spots.cheatMenuSoap then return end
  local vanilla = spots.CanWashWithSoap
  spots.CanWashWithSoap = function(self, user)
    if self.Properties.guidSoap ~= '' and user.inventory:FindItem('99733d2b-1e54-40a9-a15b-bb637f1feed5') then return true, nil end
    return vanilla(self, user)
  end
  spots.cheatMenuSoap = true
end
pcall(K.knightsSoap)
-- { guid, amount } entries; items this copy of the game lacks (DLC) are skipped
function K.bundle(list)
  local added = 0
  for _, it in ipairs(list) do if pcall(K.add, it[1], it[2] or 1, it[3]) then added = added + 1 end end
  return 'Added ' .. added .. ' of ' .. #list .. ' kinds.'
end
function K.clearHarm()
  local s = player.soul
  for part = 1, 6 do pcall(s.HealBleeding, s, 1000, part) end
  for _, g in ipairs(HARM) do pcall(s.RemoveAllBuffsByGuid, s, g) end
end
function K.cure()
  local s = player.soul
  if K2 then
    for _, g in ipairs(CURE_ADD) do pcall(s.AddBuff, s, g) end
  else
    pcall(s.SetState, s, 'alcoholism', 0)
    pcall(s.RemoveAllBuffsByGuid, s, '4add60ab-9015-4e56-9f7a-cb19345d6d49') -- Test Potion: Invincible
  end
  for _, g in ipairs(CURE_REMOVE) do pcall(s.RemoveAllBuffsByGuid, s, g) end
  K.clearHarm()
  return 'Cured: injuries, bleeding, poison, drunkenness, hangover.'
end
function K.wash(e)
  local a = (e or player).actor
  if K2 then a:WashDirtAndBlood(1, 1) else a:WashDirtAndBlood(1) end
  pcall(a.CleanDirt, a, 1)
  return 'Washed off dirt and blood.'
end
function K.myHorse()
  if K2 then
    local ok, w = pcall(player.player.GetPlayerHorse, player.player)
    if not ok or not w then return nil end
    local okE, h = pcall(XGenAIModule.GetEntityByWUID, w)
    return okE and h and h.soul and h or nil
  end
  local ok, h = pcall(function() local id = player.player:GetHorseId() return id and System.GetEntity(id) end)
  return ok and type(h) == 'table' and h.soul and h or nil
end
-- on horseback SetWorldPos on Henry does nothing: move the horse he sits on
function K.ridden()
  local ok, mounted = pcall(function() return player.human:IsMounted() end)
  if not (ok and mounted) then return nil end
  for _, e in pairs(System.GetEntitiesInSphere(player:GetWorldPos(), 4) or {}) do
    local okR, rider = pcall(function() return e.horse and e.horse:HasRider() end)
    if okR and rider then return e end
  end
end
function K.tp(x, y, z, lift)
  local ok, tz = pcall(System.GetTerrainElevation, { x = x, y = y, z = 0 })
  tz = ok and tonumber(tz) or nil
  if not z then z = (tz or player:GetWorldPos().z) + 0.5 elseif lift and tz and tz > z then z = tz end
  ;(K.ridden() or player):SetWorldPos({ x = x, y = y, z = z + 0.5 })
end
function K.near(ahead, side)
  local pos, dir = player:GetWorldPos(), player:GetWorldDir()
  return { x = pos.x + ahead * dir.x - side * dir.y, y = pos.y + ahead * dir.y + side * dir.x, z = pos.z + 0.3 }
end
function K.restore(e)
  if not K2 then e.soul:SetState('health', 100) e.soul:SetState('stamina', 1000) return end
  if e.actor and e.actor.Revive then
    local ok, dead = pcall(function() return e.soul:GetState('health') <= 0 end)
    if ok and dead then pcall(e.actor.Revive, e.actor) end
  end
  e.soul:SetState('health', 100)
  for _, s in ipairs({ 'stamina', 'exhaust', 'hunger' }) do pcall(e.soul.SetState, e.soul, s, s == 'stamina' and 1000 or 100) end
  for part = 1, 6 do pcall(e.soul.HealBleeding, e.soul, 1000, part) end
end
function K.dog()
  if not K2 then
    for _, n in ipairs({ 'player_dogCompanion_vorech', 'player_dogCompanion_flek' }) do
      local e = System.GetEntityByName(n)
      if e and e.soul then return e end
    end
    return nil
  end
  local e = System.GetEntityByName('tvez_vorech')
  if e and e.soul then return e end
  local ok, dogs = pcall(System.GetEntitiesByClass, 'Dog')
  for _, d in pairs(ok and dogs or {}) do
    local okF, f = pcall(AI.GetFactionOf, d.id)
    if okF and f == 'animalCompanions' then return d end
  end
end
-- KCD2: the indulgence box's call; KCD1: the places' wanted levels and the towns' anger
function K.forgive()
  local s = player.soul
  for _, g in ipairs(PUNISH) do pcall(s.RemoveAllBuffsByGuid, s, g) end
  if K2 then
    RPG.ReconcileWithPublicFriends()
    return 'Reputation restored as after an indulgence; brand, pillory and beating effects removed.'
  end
  local n = 0
  for _, loc in pairs(RPG.GetLocations() or {}) do
    local ok, w = pcall(loc.GetWantedLevel, loc)
    if ok and (tonumber(w) or 0) > 0 then n = n + 1 end
    pcall(loc.SetWantedLevel, loc, 0)
  end
  for _, f in pairs(RPG.GetFactions() or {}) do
    local ok, a = pcall(f.GetAngriness, f)
    if ok and (tonumber(a) or 0) > 0 then pcall(f.AddAngriness, f, -tonumber(a)) end
  end
  return 'Wanted level cleared in ' .. n .. ' places; jail penalties removed.'
end
)lua";

static const char* const LIB_B = R"lua(
-- Townsfolk around the player. KCD2: by faction name (the trees under "civilians" in FactionTree.xml, without their
-- enemy groups); KCD1: by faction and superfaction id (faction.xml).
local TOWN2, NOT_TOWN2 = { 'kutnohorsko_', 'trosecko_', 'klaster', 'civilians' }, { 'enem', 'badguys', 'rogues', 'bums', 'utoknamalesov', 'pusko' }
local TOWN1 = { [1] = 1, [3] = 1, [4] = 1, [13] = 1, [17] = 1, [18] = 1, [23] = 1, [24] = 1, [27] = 1, [31] = 1, [37] = 1, [38] = 1, [39] = 1,
 [40] = 1, [42] = 1, [46] = 1, [47] = 1, [48] = 1, [96] = 1, [100] = 1 }
local SUPER1 = { [3] = 1, [6] = 1, [11] = 1, [15] = 1 }
function K.people()
  local out = {}
  for _, e in pairs(System.GetEntitiesInSphere(player:GetWorldPos(), 3000) or {}) do
    if e ~= player and e.soul then
      local okF, fid = pcall(e.soul.GetFactionID, e.soul)
      if K2 then
        local f = okF and fid and RPG.GetFactionById(fid) or nil
        local okA, ai = pcall(AI.GetFactionOf, e.id)
        local name, town = string.lower((okA and ai or '') .. ' ' .. tostring(f)), false
        for _, p in ipairs(TOWN2) do if string.find(name, p, 1, true) then town = true end end
        for _, p in ipairs(NOT_TOWN2) do if string.find(name, p, 1, true) then town = false end end
        if town and e.actor then out[#out + 1] = { e = e, f = f } end
      else
        local okS, sid = pcall(e.soul.GetSuperfaction, e.soul, 'Original')
        if (okF and TOWN1[tonumber(fid)]) or (okS and SUPER1[tonumber(sid)]) then out[#out + 1] = { e = e } end
      end
    end
  end
  return out
end
function K.rep(p)
  local ok, r
  if K2 then ok, r = pcall(function() return p.f:GetReputation() end)
  else ok, r = pcall(p.e.soul.GetRelationship, p.e.soul, player.this.id, 'Current') end
  r = ok and tonumber(r) or nil
  if r and r > 1 then r = r / 100 end
  return r
end
function K.repStatus()
  local lowest, sum, n = nil, 0, 0
  for _, p in ipairs(K.people()) do
    local r = K.rep(p)
    if r then n = n + 1 sum = sum + r if not lowest or r < lowest then lowest = r end end
  end
  if n == 0 then return 'No townsfolk nearby.' end
  local function pct(v) return math.floor(math.max(0, math.min(1, v)) * 100 + 0.5) end
  return string.format('Reputation with %d people: lowest %d, average %d of 100.', n, pct(lowest), pct(sum / n))
end
-- a region is a couple of thousand people; all in one frame froze KCD2, so 40 every 50 ms
function K.repStep(ids, from)
  for i = from, math.min(from + 39, #ids) do
    local e = System.GetEntity(ids[i])
    if e and e.soul then pcall(e.soul.ModifyPlayerReputation, e.soul, 'best_friend', false) end
  end
  if from + 40 <= #ids then Script.SetTimer(50, function() K.repStep(ids, from + 40) end) end
end
function K.repBest()
  local people, seen, ids = K.people(), {}, {}
  if K2 then
    -- one change per town group: one per person stays in the save and slows every later reputation lookup
    for _, p in ipairs(people) do
      local key = tostring(p.f)
      if p.f and not seen[key] then
        seen[key] = true
        local r = K.rep(p)
        if r and r < 0.95 then pcall(p.f.AddReputation, p.f, 'best_friend') end
      end
    end
  else
    for _, f in pairs(RPG.GetFactions() or {}) do
      local ok, a = pcall(f.GetAngriness, f)
      if ok and (tonumber(a) or 0) > 0 then pcall(f.AddAngriness, f, -tonumber(a)) end
    end
  end
  for _, p in ipairs(people) do
    local r
    if K2 then
      local ok, v = pcall(p.e.soul.GetRelationship, p.e.soul, player.this.id)
      r = ok and tonumber(v)
    else r = K.rep(p) end
    if r and r < 0.95 then ids[#ids + 1] = p.e.id end
  end
  if K2 and #people > 0 then
    if #ids > 0 then K.repStep(ids, 1) end
    return 'Best reputation with ' .. #people .. ' people.'
  end
  if #ids == 0 then return 'No townsfolk nearby (or all at the top already).' end
  K.repStep(ids, 1)
  return 'Best reputation with ' .. #ids .. ' people.'
end
-- KCD2: every shop within 30 m gets at least 5,000 groschen (the transaction takes it from Henry: given back).
-- KCD1: the nearest merchant within 8 m is restocked.
function K.traders()
  if not K2 then
    local best, bestD, pos = nil, 64, player:GetWorldPos()
    for _, e in pairs(System.GetEntitiesInSphere(pos, 8) or {}) do
      if e ~= player and e.soul then
        local ok, sid = pcall(Shops.GetShopDBIdByKeeper, e.id)
        if ok and tonumber(sid) and tonumber(sid) >= 0 then
          local p = e:GetWorldPos()
          local d = (p.x - pos.x) ^ 2 + (p.y - pos.y) ^ 2 + (p.z - pos.z) ^ 2
          if d < bestD then best, bestD = e, d end
        end
      end
    end
    if not best then return 'Stand next to a merchant first.' end
    local shop = Shops.GetShopDBIdByKeeper(best.id)
    local before = tonumber(Shops.GetShopMoney(best.id)) or 0
    Shops.RestockShop(shop, false)
    if (tonumber(Shops.GetShopMoney(best.id)) or 0) <= before then Shops.RestockShop(shop, true) end
    return string.format("Merchant's money: %d groschen.", math.floor((tonumber(Shops.GetShopMoney(best.id)) or 0) / UNIT))
  end
  local want, purse, count = 5000 * UNIT, player.inventory:GetMoney(), 0
  for _, e in pairs(System.GetEntitiesInSphere(player:GetWorldPos(), 30) or {}) do
    if e ~= player and e.soul then
      local okS, shop = pcall(Shops.GetShopDBIdByKeeper, e.id)
      if okS and type(shop) == 'number' and shop >= 0 and shop ~= 999 then
        local okM, money = pcall(Shops.GetShopMoney, e.id)
        money = okM and tonumber(money) or 0
        if money < want then pcall(Shops.DoMoneyTransaction, e.id, want - money, false) end
        count = count + 1
      end
    end
  end
  local diff = purse - player.inventory:GetMoney()
  if diff > 0 then K.add(MONEY, math.floor(diff * UNIT + 0.5), true) end
  if count == 0 then return 'No trader within 30 m.' end
  return "Traders' money topped up to 5,000 groschen: " .. count .. '.'
end
-- KCD1: everyone within 80 m starts the day's schedule over (the KCD1 Cheat Menu's ResetRoutines, the game's own request)
function K.routines()
  local count = 0
  for _, e in pairs(System.GetEntitiesInSphere(player:GetWorldPos(), 80) or {}) do
    if e ~= player and (e.class == 'NPC' or e.class == 'NPC_Female') and e.soul and e.this and e.this.id and not e:IsDead()
        and pcall(XGenAIModule.SendMessageToEntity, e.this.id, 'daycycle:restartRequest', '') then count = count + 1 end
  end
  if count == 0 then return 'Nobody within 80 m.' end
  return 'Routines reset for ' .. count .. ' people.'
end
-- everyone hostile to Henry within 40 m gets the game's big morale hit (KCD1: its 20 s "no morale") and its surrender state
function K.scare()
  local count = 0
  for _, e in pairs(System.GetEntitiesInSphere(player:GetWorldPos(), 40) or {}) do
    if e ~= player and e.soul and e.actor then
      local ok1, h1, ok2, h2
      if K2 then
        ok1, h1 = pcall(AI.Hostile, e.id, player.id)
        ok2, h2 = pcall(AI.Hostile, player.id, e.id)
      elseif e.human then
        -- AI.Hostile knows nobody in KCD1; disliking Henry alone is not enough, villagers can too: the weapon must be out
        ok1, h1 = pcall(AI.IsPersonallyHostile, e.id, player.id)
        ok2, h2 = pcall(function() return e.soul:GetRelationship(player.this.id) < 0 and e.human:IsWeaponDrawn() end)
      end
      if (ok1 and h1) or (ok2 and h2) then
        pcall(e.soul.AddBuff, e.soul, K2 and '549119f2-d5c9-43f7-ab52-487b0a262d47' or '60e8260f-026a-491e-90c3-b3738aae3c8a')
        pcall(e.soul.AddBuff, e.soul, '5d070c0b-5891-4e1e-83c5-72120a90b015')
        count = count + 1
      end
    end
  end
  return 'Enemies scared: ' .. count .. '.'
end
-- the game's animal classes with a soul from its wildlife spawners (KCD1: soul.xml animal_boar, animal_deer; it has no wolf)
local ANIMALS = { deer = { 'RoeDeerBuck', '6aba275d-cb17-4d5f-b46d-c9c2ca954aba' }, stag = { 'RedDeerStag', 'e6ff4f52-9e77-4b81-9e6d-aef3c4aeb627' },
 boar = { 'Boar', '9988bac0-35be-4e4c-b1af-2fc16c4168c2' }, wolf = { 'Wolf', 'f9418bb6-2f37-48f9-bae9-5a382aaa3533' } }
if not K2 then ANIMALS = { stag = { 'RedDeer', '4edc5ad5-51be-0cd2-be9d-6ead0aabcf88' }, boar = { 'Boar', '4ba0a861-869f-30e3-941b-aa3872f1c6a3' } } end
function K.animals(kind, count)
  local a, spawned = ANIMALS[kind], 0
  for i = 1, count do
    K78_SPAWNS = (K78_SPAWNS or 0) + 1
    local ok, e = pcall(System.SpawnEntity, { class = a[1], name = 'K78Spawn_' .. kind .. '_' .. K78_SPAWNS,
      position = K.near(10, (i - (count + 1) / 2) * 2.5), properties = { [K2 and 'guidSharedSoulId' or 'sharedSoulGuid'] = a[2] } })
    if ok and e then spawned = spawned + 1 end
  end
  if spawned == 0 then error('the game spawned nothing') end
  return spawned .. ' spawned ahead of you.'
end
-- the person the camera looks at, within 8 m
function K.front()
  local pos = player:GetWorldPos()
  local okD, dir = pcall(System.GetViewCameraDir)
  if not okD or type(dir) ~= 'table' then dir = player:GetDirectionVector(1) end
  local dl = math.sqrt(dir.x * dir.x + dir.y * dir.y)
  if dl < 0.01 then return nil end
  local best, bestD
  for _, e in pairs(System.GetEntitiesInSphere(pos, 8) or {}) do
    local okH, health = pcall(function() return e.soul:GetState('health') end) -- e:IsDead() misses a freshly killed one
    if e ~= player and e.soul and e.actor and e.human and not (okH and tonumber(health) and health <= 0) then -- never a horse or a corpse lying closer
      local p = e:GetWorldPos()
      local dx, dy = p.x - pos.x, p.y - pos.y
      local d = math.sqrt(dx * dx + dy * dy)
      if d > 0.2 and (dx * dir.x + dy * dir.y) / (d * dl) > 0.82 and (not bestD or d < bestD) then best, bestD = e, d end
    end
  end
  return best
end
function K.person(what)
  local e = K.front()
  if not e then return 'Nobody in front of you.' end
  local name = tostring(e:GetName())
  if what == 'heal' then
    pcall(e.soul.AddBuff, e.soul, 'bd22f98a-e61f-4d83-b39c-79d1d85b6b91') -- remove_unconsciousness
    e.soul:SetState('health', 1000) -- stops at the maximum (soldiers have 300)
    pcall(e.soul.SetState, e.soul, 'stamina', 1000)
    return 'Healed ' .. name .. '.'
  elseif what == 'knockout' then
    -- from behind the game's own takedown, else its 60 s "unconscious" buff
    local okC, can = pcall(player.actor.CanStealthKnockout, player.actor, e.id)
    if okC and (can == true or can == 1) then pcall(player.actor.RequestKnockOut, player.actor, e.id)
    else pcall(e.soul.AddBuff, e.soul, 'f8d60fe4-e2c1-420a-946a-213e1cd09264') end
    return 'Knocked out ' .. name .. '.'
  elseif what == 'kill' then
    e.soul:DealDamage(10000, 10000) -- with a fourth value true (the devs' q.dd) he is dead but stays standing
    return 'Killed ' .. name .. '.'
  end
  e.soul:ModifyPlayerReputation('best_friend', false)
  return 'Befriended ' .. name .. '.'
end
)lua";

static const char* const LIB_C = R"lua(
-- HasPerk stays false for most perks added this way (243 of 244 in KCD2, 2026-11-30), so the session's own adds are
-- remembered, as the Cheat Menus do
function K.addPerks(list)
  local s, n = player.soul, 0
  K78_PERKS = K78_PERKS or {}
  for _, g in ipairs(list) do
    local ok, has = pcall(s.HasPerk, s, g, false)
    if not (ok and has) and not K78_PERKS[g] and pcall(s.AddPerk, s, g) then K78_PERKS[g] = true n = n + 1 end
  end
  return n
end
function K.removePerks(list)
  local s, n = player.soul, 0
  K78_PERKS = K78_PERKS or {}
  for _, g in ipairs(list) do
    local ok, has = pcall(s.HasPerk, s, g, false)
    if ((ok and has) or K78_PERKS[g]) and pcall(s.RemovePerk, s, g) then n = n + 1 end
    K78_PERKS[g] = nil
  end
  return n
end
-- the barber's styles, applied as the barber does (KCD2: barber_option.xml in its ui_order; KCD1: BarberUtils.lua, so_barber.xml)
local HAIRS = { 'm_hair_henry', 'm_hair_barber_11', 'm_hair_barber_16', 'm_hair_barber_07', 'm_hair_barber_13', 'm_hair_barber_14',
 'm_hair_barber_08', 'm_hair_barber_02', 'm_hair_barber_12', 'm_hair_barber_05', 'm_hair_barber_10', 'm_hair_barber_15',
 'm_hair_barber_03', 'm_hair_barber_01', 'm_hair_barber_06', 'm_hair_barber_04', 'm_hair_barber_09' }
local BEARDS = { 'm_beard_00', 'm_beard_18', 'm_beard_17', 'UC_beard_barber_02', 'UC_beard_barber_03', 'm_beard_13', 'UC_beard_barber_07',
 'UC_beard_barber_06', 'm_beard_16', 'UC_beard_barber_04', 'UC_beard_barber_01', 'UC_beard_barber_08', 'm_beard_04', 'UC_beard_barber_05' }
function K.style(hair)
  local list = K2 and (hair and HAIRS or BEARDS) or hair and BarberUtils.hairGUIDs or BarberUtils.beardGUIDs
  K78_STYLE = K78_STYLE or {}
  local i = (K78_STYLE[hair and 1 or 2] or 0) % #list + 1
  K78_STYLE[hair and 1 or 2] = i
  local b = Barber:Create(player.soul)
  if hair then b:TryHair(list[i]) else b:TryBeard(list[i]) end
  b:Commit() -- without it Destroy puts the old style back
  Barber:Destroy(b)
  return string.format(hair and 'Hairstyle %d of %d.' or 'Beard %d of %d.', i, #list)
end
-- KCD1: as the game's quests (step 0) and its debug scripts (every single step) do; the ids are recipe.xml's
function K.recipes()
  local ids = { 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 41, 42, 43, 45, 47, 48 }
  for _, id in ipairs(ids) do for step = 0, 9 do RPG.UnlockRecipe(player.id, id, step) end end
  return 'Recipes learned: ' .. #ids .. '.'
end
-- KCD1: all of them, unasked: GetItemOwner says "Henry" too for a stolen item whose owner is gone
function K.unsteal()
  for _, id in pairs(player.inventory:GetInventoryTable() or {}) do ItemManager.SetItemOwner(id, player.this.id, false) end
  return 'Everything you carry is yours now.'
end
-- KCD1: Henry's trunks all share one inventory (Scripts.pak final/sa_land.xml); no other two do
function K.trunk()
  local count, best = {}, nil
  for _, class in ipairs({ 'Stash', 'AnimStash' }) do
    for _, e in pairs(System.GetEntitiesByClass(class) or {}) do
      local ok, inv = pcall(e.GetInventory, e)
      if ok and inv then
        local k = tostring(inv)
        count[k] = (count[k] or 0) + 1
        if count[k] > 1 and (not best or count[k] > count[tostring(best.inv)]) then best = { id = e.id, inv = inv } end
      end
    end
  end
  if not best then return 'Henry has no trunk yet.' end
  player.actor:OpenInventory(best.id, E_IM_Store, best.inv, '')
  return "Henry's trunk is open."
end
-- 0 Auto, 1 Rain, 2 Clear. KCD1 quests change the rain override themselves.
function K.weather(v)
  if not K2 then
    if not K78_Rain then
      local rain = {}
      function rain:onLoad() self.previous = nil end
      function rain:apply(target)
        local key = 'wh_env_RainIntensityOverride'
        local current = tonumber(System.GetCVar(key))
        if not current then error('Rain override unavailable.') end
        if not self.target or math.abs(current - self.target) > 0.0001 then self.previous = current end
        local value = target or self.previous or -1
        if math.abs(current - value) > 0.0001 then
          System.SetCVar(key, value)
          EnvironmentModule.ForceImmediateWeatherUpdate()
        end
        self.target = target
        if not target then self.previous = nil end
      end
      UIAction.RegisterEventSystemListener(rain, 'System', 'OnQuickLoadingComplete', 'onLoad')
      K78_Rain = rain
    end
    -- Distinguish our rain from the exact 1 set by the Skalitz and Talmberg storms.
    K78_Rain:apply(v == 1 and 0.999 or v == 2 and 0 or nil)
    return v == 1 and 'Rain.' or v == 2 and 'Rain stopped.' or 'Weather back to automatic.'
  end
  -- KCD2 also needs the cvars used by DebugUtils.RainOn/RainOff.
  if K78_RAIN_TH == nil then
    local _, th = pcall(System.GetCVar, 'wh_env_rainthreshold')
    K78_RAIN_TH = th ~= nil and th ~= '' and tostring(th) or '1'
  end
  pcall(System.SetCVar, 'wh_env_RainIntensityOverride', v == 1 and '1' or v == 2 and '0' or '-1')
  pcall(System.SetCVar, 'wh_env_raindebug', v == 1 and '1' or '0')
  pcall(System.SetCVar, 'wh_env_rainthreshold', v == 1 and '0' or K78_RAIN_TH)
  pcall(EnvironmentModule.RebuildClouds)
  pcall(EnvironmentModule.ForceImmediateWeatherUpdate)
  return v == 1 and 'Rain.' or v == 2 and 'Clear sky.' or 'Weather back to automatic.'
end
-- KCD2 towns: the middle of everyone whose entity name starts with the town's prefix (10 or more people)
function K.town(prefix)
  local xs, ys = {}, {}
  local ok, all = pcall(System.GetEntities)
  if not ok or type(all) ~= 'table' then all = System.GetEntitiesInSphere(player:GetWorldPos(), 100000) or {} end
  for _, e in pairs(all) do
    if e.soul and e.actor and e ~= player then
      local okN, name = pcall(e.GetName, e)
      if okN and type(name) == 'string' and string.sub(name, 1, 5) == prefix .. '_' then
        local p = e:GetWorldPos()
        xs[#xs + 1], ys[#ys + 1] = p.x, p.y
      end
    end
  end
  if #xs < 10 then return 'Nobody found there: that town is on the other map.' end
  table.sort(xs) table.sort(ys)
  local x, y = xs[math.floor((#xs + 1) / 2)], ys[math.floor((#ys + 1) / 2)]
  K.tp(x, y)
  return string.format('Teleported (%.0f, %.0f; %d people there).', x, y, #xs)
end
-- KCD1: the door or chest Henry looks at, else the nearest locked one within 3 m; key-only locks are left alone
function K.unlock()
  local function locked(e)
    if type(e) ~= 'table' or type(e.Unlock) ~= 'function' then return false end
    if type(e.IsLocked) == 'function' then
      local ok, l = pcall(e.IsLocked, e)
      if ok then return l == true or l == 1 end
    end
    return e.bLocked == 1 or e.bLocked == true or e.locked == 1 or e.locked == true
  end
  local ok, e = pcall(function()
    local n = Physics.RayWorldIntersection(System.GetViewCameraPos(), vecScale(System.GetViewCameraDir(), 4), 1, ent_all, player.id, nil, g_HitTable)
    return n and n > 0 and g_HitTable[1] and g_HitTable[1].entity
  end)
  e = ok and e or nil
  if not locked(e) then
    e = nil
    local pos, bestD = player:GetWorldPos(), 9
    for _, x in pairs(System.GetEntitiesInSphere(pos, 3) or {}) do
      if locked(x) then
        local p = x:GetWorldPos()
        local d = (p.x - pos.x) ^ 2 + (p.y - pos.y) ^ 2 + (p.z - pos.z) ^ 2
        if d < bestD then e, bestD = x, d end
      end
    end
  end
  if not e then return 'Nothing locked in front of you.' end
  local lock = e.Properties and e.Properties.Lock
  if lock and (lock.bCanLockPick == 0 or lock.bCanLockPick == false) then return 'This lock needs its key.' end
  e:Unlock()
  return 'Unlocked.'
end
)lua";

// KCD2: the items other mods add, one "guid|name" per line, for "Give item". A short version of the Cheat Menu's tab "Mods"
// (cheat_menu.lua, CheatMenu.LoadModItems): the same rows, no stats. Runs after GAME_ITEM_TABLES (data.inl).
static const char* const LIB_MODITEMS = R"lua(
local DIR = 'Libs/Tables/item/'
local function Read(path) local ok, s = pcall(System.LoadTextFile, path) return ok and type(s) == 'string' and s or '' end
local function Files(dir) local ok, f = pcall(System.ScanDirectory, dir, SCANDIR_FILES) return ok and type(f) == 'table' and f or {} end
local mods, known, rows, want, text = {}, {}, {}, {}, {}
for _, f in ipairs(Files('Libs/Tables/item')) do
  f = string.lower(f)
  if string.find(f, '^item__.+%.xml$') and not OWN[f] then mods[#mods + 1] = f end
end
if #mods == 0 then return '' end
table.sort(mods)
-- a mod's row with one of the game's ids only changes that item, which is in the list already
for f in pairs(OWN) do for id in string.gmatch(Read(DIR .. f), ' Id="([^"]+)"') do known[string.lower(id)] = true end end
for _, f in ipairs(mods) do
  for attrs in string.gmatch((string.gsub(Read(DIR .. f), '<!%-%-.-%-%->', '')), '<[%w_]+%s([^>]*)>') do
    local a = {}
    for k, _, v in string.gmatch(attrs, "([%w_]+)%s*=%s*([\"'])(.-)%2") do a[k] = v end
    local id = string.lower(a.Id or '')
    if id ~= '' and not known[id] and (a.UIName or '') ~= '' and a.IsQuestItem ~= 'true' then
      known[id], want[string.lower(a.UIName)] = true, true
      rows[#rows + 1] = a
    end
  end
end
for _, f in ipairs(#rows > 0 and Files('Localization') or {}) do
  local patch = string.find(f, '__', 1, true)
  if patch or string.lower(f) == 'text_ui_items.xml' then
    for row in string.gmatch(Read('Localization/' .. f), '<Row>(.-)</Row>') do
      local c = {}
      for cell in string.gmatch(row, '<Cell>([^<]*)</Cell>') do c[#c + 1] = cell end
      local key = string.lower(c[1] or '')
      if want[key] and (patch or not text[key]) then text[key] = c[3] or c[2] end
    end
  end
end
local count = {}
for _, a in ipairs(rows) do
  local name = text[string.lower(a.UIName)] or a.Name or a.UIName
  name = string.gsub(string.gsub(name, '&apos;', "'"), '&quot;', '"')
  name = string.gsub(name, '^%s+', '')   -- some texts start with a line break
  a.shown = string.gsub(string.gsub(name, '&amp;', '&'), '[|\r\n]', ' ')
  count[a.shown] = (count[a.shown] or 0) + 1
end
for i, a in ipairs(rows) do   -- many mods give all colours of a piece one name
  rows[i] = a.Id .. '|' .. a.shown .. (count[a.shown] > 1 and a.Name and ' [' .. a.Name .. ']' or '')
end
return table.concat(rows, '\n')
)lua";
