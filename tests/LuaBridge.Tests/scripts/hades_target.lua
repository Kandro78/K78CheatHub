-- LuaTarget script: stubs of the Hades globals the adapter and the mod's main.lua touch. As in the game, they appear only
-- after a few frames (scripts still loading), so the adapter has to wait. Prints what the test reads back.
local loaded_at = 3
local frames = 0
local original_codex

local function load_scripts()
  SaveIgnores = { SaveIgnores = true }
  if HADES_MOD_ON then CheatMenu_BuildCategories = function() return {} end end -- ModImporter put the mod in
  LootData = {}
  for _, n in ipairs({ "ZeusUpgrade", "PoseidonUpgrade", "AthenaUpgrade", "AresUpgrade", "AphroditeUpgrade", "ArtemisUpgrade",
    "DionysusUpgrade", "DemeterUpgrade", "HermesUpgrade", "TrialUpgrade", "WeaponUpgrade" }) do
    LootData[n] = { BoonInfoIcon = n .. "Icon", Icon = n .. "Icon" }
  end
  ScreenData = { GhostAdmin = { ResourceOrder = { "UISkins", "Gems", "MetaPoints", "LockKeys", "SuperGems", "SuperLockKeys",
    "GiftPoints", "SuperGiftPoints" } } }
  ResourceData = { Gems = { TitleName = "GemDrop" }, MetaPoints = { TitleName = "RoomRewardMetaPointDrop" },
    LockKeys = { TitleName = "LockKeyDrop" }, SuperGems = { TitleName = "SuperGemDrop" },
    SuperLockKeys = { TitleName = "SuperLockKeyDrop" }, GiftPoints = { TitleName = "GiftDrop" },
    SuperGiftPoints = { TitleName = "SuperGiftDrop" } }
  WeaponSets = { HeroMeleeWeapons = { "SwordWeapon", "SpearWeapon" } }
  GameState = { WeaponsUnlocked = {} }
  CurrentRun = { Hero = { ObjectId = 1, Health = 100000, MaxHealth = 100 }, CurrentRoom = {}, Money = 0 }

  function Damage(victim, args) victim.Health = victim.Health - 1 end
  function CalculateDamageMultipliers() return 1 end
  function GetRarityChances() return {} end
  function GetEligibleLootNames(names) return names or {} end
  function BeginOpeningCodex() end
  original_codex = BeginOpeningCodex
  function OnControlPressed() error("the trainer must not bind game controls") end
  function IsControlDown() return false end
  function GetDisplayName(args) return "N:" .. args.Text end
  function AddMoney(n) CurrentRun.Money = CurrentRun.Money + n end
  for _, n in ipairs({ "Heal", "thread", "UpdateHealthUI", "AddMaxHealth", "AddLastStand", "UpdateLifePips",
    "DestroyRequiredKills", "wait", "AddRerolls", "CreateLoot", "AddResource", "UnlockEntireCodex", "IsEmpty" }) do
    _G[n] = function() end
  end
end

local last_hp, last_money
function frame()
  frames = frames + 1
  if frames == loaded_at then load_scripts() end
  if frames < loaded_at then return end
  Damage(CurrentRun.Hero, {}) -- through the mod's wrapper once it is loaded
  if CurrentRun.Hero.Health ~= last_hp then last_hp = CurrentRun.Hero.Health; print("hp " .. last_hp) end
  if CurrentRun.Money ~= last_money then last_money = CurrentRun.Money; print("money " .. last_money) end
  if SaveIgnores.TRAINER and SaveIgnores.TRAINER_DIR and SaveIgnores.TRAINER_HOST then print("ignored") end
  if BeginOpeningCodex ~= original_codex then print("codex wrapped") end
end
