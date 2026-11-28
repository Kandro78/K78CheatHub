-- LuaTarget script: stubs of the Hades II globals the adapter and the mod's main.lua touch. SetConfigOption is an engine
-- function (there from the start); the script globals appear only after a few frames (scripts still loading), so the
-- adapter has to wait. Prints what the test reads back.
local loaded_at = 3
local frames = 0
local config = { DamageTakenMultiplier = 1, DamageMultiplier = 1 }

function SetConfigOption(args) config[args.Name] = args.Value end

local function load_scripts()
  LootData = {
    ZeusUpgrade = { GodLoot = true, Icon = "ZeusIcon" }, HeraUpgrade = { GodLoot = true, Icon = "HeraIcon" },
    PoseidonUpgrade = { GodLoot = true, Icon = "PoseidonIcon" }, TestUpgrade = { GodLoot = true, DebugOnly = true },
    HermesUpgrade = {}, SpellDrop = { DoorIcon = "SeleneDoor" }, TrialUpgrade = {}, WeaponUpgrade = {},
  }
  ResourceDisplayOrderData = { "MetaCurrency", "PlantA", "OreA", "MysteryResource" }
  ResourceData = { MetaCurrency = {}, PlantA = {}, OreA = {}, MysteryResource = {} }
  ScreenData = { GhostAdmin = {}, InventoryScreen = { ItemCategories = {
    { Name = "InventoryScreen_SeedsTab", "PlantA", "MysteryResource" },
    { Name = "InventoryScreen_OreTab", "OreA", "MetaCurrency" },
    { Name = "InventoryScreen_PinsTab" },
  } } }
  TraitRarityData = { RarityValues = { Common = 1, Rare = 2, Epic = 3, Heroic = 4, Legendary = 5 } }
  WeaponShopItemData, TraitData, WorldUpgradeData = {}, {}, {}
  GameState = { WeaponsUnlocked = {}, WorldUpgrades = {} }
  SessionState = {}
  CodexStatus = {}
  CurrentRun = { Hero = { ObjectId = 1 }, Rerolls = 0 }

  function UpdateConfigOptionCache() end
  function GetRarityChances() return {} end
  function ManaDelta() end
  function GetEligibleLootNames(names) return names or {} end
  function GetDisplayName(args) return "N:" .. args.Text end
  function AddRerolls(source, args) CurrentRun.Rerolls = CurrentRun.Rerolls + args.Amount end
  for _, n in ipairs({ "Heal", "thread", "UpdateHealthUI", "AddMaxHealth", "AddMaxMana", "DestroyRequiredKills", "wait",
    "GushMoney", "CreateLoot", "AddResource", "UnlockWorldUpgrade" }) do
    _G[n] = function() end
  end
end

local last_taken, last_rerolls
function frame()
  frames = frames + 1
  if frames == loaded_at then load_scripts() end
  if frames < loaded_at then return end
  if config.DamageTakenMultiplier ~= last_taken then last_taken = config.DamageTakenMultiplier; print("taken " .. last_taken) end
  if CurrentRun.Rerolls ~= last_rerolls then last_rerolls = CurrentRun.Rerolls; print("rerolls " .. last_rerolls) end
  if rawget(_G, "rom") ~= nil then print("rom leaked") end
  if rawget(_G, "CheatMenu_PressItem") ~= nil then print("mod loaded") end
end
