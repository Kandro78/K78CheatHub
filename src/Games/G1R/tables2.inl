// Generated from the G1R Cheat Menu's pages (AchievementsPage.as, NpcsPage.as, ItemsPage.as, SkillsPage.as); do not edit by hand.
constexpr Named ACHIEVEMENTS[] = {
    { "Complete chapter 2", "ACH_STORY_01" },
    { "Complete chapter 3", "ACH_STORY_02" },
    { "Complete chapter 4", "ACH_STORY_03" },
    { "Complete chapter 5", "ACH_STORY_04" },
    { "Complete chapter 6", "ACH_STORY_05" },
    { "Enter the Sleeper Temple", "ACH_STORY_06" },
    { "Learn Orcish level 2", "ACH_Story_07" },
    { "Complete the 'Escape Plan' quest", "ACH_Story_08" },
    { "Complete Cavalorn's book quests", "ACH_Story_09" },
    { "Complete the Chromanin quests", "ACH_Story_10" },
    { "Spare Gomez's life", "ACH_Story_11" },
    { "Join the Old Camp", "ACH_Camp_01" },
    { "Join the New Camp", "ACH_Camp_02" },
    { "Join the Swamp Camp", "ACH_Camp_03" },
    { "Rank up in any guild", "ACH_Rank_01" },
    { "Get all maps", "ACH_Maps_01" },
    { "Master all melee weapons", "ACH_Weapons_01" },
    { "Master all ranged weapons", "ACH_Weapons_02" },
    { "Reach the 6th magic circle", "ACH_Mage_01" },
    { "Transform into all creatures", "ACH_Mage_02" },
    { "3 elemental damage types on one enemy", "ACH_Mage_03" },
    { "Get the ore armor", "ACH_Armor_01" },
    { "Get all mods for an armor", "ACH_Armor_02" },
    { "Pickpocket 20 characters", "ACH_Thief_01" },
    { "Pick 20 locks", "ACH_Thief_02" },
    { "Craft your first item", "ACH_Crafter_01" },
    { "Craft 5 weapons", "ACH_Crafter_02" },
    { "Craft 10 potions", "ACH_Crafter_03" },
    { "Craft a scroll", "ACH_Crafter_04" },
    { "Defeat 10 enemies with your fists", "ACH_Fight_01" },
    { "Parry 5 times without taking damage", "ACH_Fight_02" },
    { "Kill 10 enemies by headshot", "ACH_Ranged_01" },
    { "Learn all lessons", "ACH_Teacher_01" },
    { "Exhaust all of Mud's dialogue", "ACH_Funny_01" },
    { "Kill an enemy by falling damage", "ACH_Funny_02" },
    { "Read 10 books", "ACH_Hidden_01" },
    { "Sneak into the Old Camp from chapter 4", "ACH_Secret_01" },
    { "Visit Xardas' room", "ACH_Secret_02" },
    { "Finish the game without sleeping", "ACH_Challenge_01" },
    { "Finish the game in permadeath mode", "ACH_Challenge_02" },
    { "Get all achievements", "ACH_All" },
    { "Get all achievements (plus)", "ACH_AllPlus" },
};
constexpr Named CREATURES[] = {
    { "Meatbug", "Meatbug" },
    { "Bloodfly", "Bloodfly" },
    { "Molerat", "Molerat" },
    { "Scavenger", "ScavengerAdult" },
    { "Rideable Scavenger", "ScavengerAdult_Rideable" },
    { "Wolf", "Wolf" },
    { "Orc Dog", "OrcDog" },
    { "Snapper", "Snapper" },
    { "Razor", "Razor" },
    { "Biter", "Biter" },
    { "Bloodhound", "Bloodhound" },
    { "Lurker", "Lurker" },
    { "Lizard", "Lizard" },
    { "Fire Lizard", "LizardFire" },
    { "Swampshark", "Swampshark" },
    { "Minecrawler", "Minecrawler" },
    { "Minecrawler Warrior", "Minecrawler_Warrior" },
    { "Harpy", "Harpy" },
    { "Shadowbeast", "ShadowBeast" },
    { "Goblin", "Goblin_Green_Sword" },
    { "Black Goblin", "Goblin_Black" },
    { "Young Troll", "TrollYoung" },
    { "Troll", "Troll" },
    { "Skeleton", "Skeleton" },
    { "Skeleton Warrior", "SkeletonWarrior" },
    { "Skeleton Mage", "SkeletonMage" },
    { "Zombie", "Zombie" },
    { "Stone Golem", "GolemStone" },
    { "Fire Golem", "GolemFire" },
    { "Ice Golem", "GolemIce" },
    { "Demon", "DemonLesser" },
};
struct ItemKind { const char* title; bool all; int count; const char* codes; };  // codes: class names separated by spaces
constexpr ItemKind ITEM_KINDS[] = {
    { "Runes", true, 1, "ItAr_Rune_Light ItAr_Rune_Heal ItAr_Rune_FireBolt ItAr_Rune_FireBall ItAr_Rune_StormOfFire ItAr_Rune_FireRain ItAr_Rune_Pyrokinesis ItAr_Rune_IceBolt ItAr_Rune_IceBlock ItAr_Rune_IceWave ItAr_Rune_BallLightning ItAr_Rune_ChainLightning ItAr_Rune_FistOfWind ItAr_Rune_StormFist ItAr_Rune_Telekinesis ItAr_Rune_Sleep ItAr_Rune_Charm ItAr_Rune_Control ItAr_Rune_DeathToTheUndead ItAr_Rune_BreathOfDeath ItAr_Rune_UrizielWaveOfDeath ItAr_Rune_TeleportToMagiciansOfFire ItAr_Rune_TeleportToMagiciansOfWater ItAr_Rune_TeleportToSwampCamp ItAr_Rune_TeleportToNecromancer ItAr_Rune_TeleportToSunkenTower" },
    { "Scrolls", true, 5, "ItAr_Scroll_Light ItAr_Scroll_Heal ItAr_Scroll_FireBolt ItAr_Scroll_FireBall ItAr_Scroll_StormOfFire ItAr_Scroll_FireRain ItAr_Scroll_Pyrokinesis ItAr_Scroll_IceBolt ItAr_Scroll_IceBlock ItAr_Scroll_IceWave ItAr_Scroll_BallLightning ItAr_Scroll_ChainLightning ItAr_Scroll_FistOfWind ItAr_Scroll_StormFist ItAr_Scroll_Telekinesis ItAr_Scroll_Sleep ItAr_Scroll_Charm ItAr_Scroll_Control ItAr_Scroll_Fear ItAr_Scroll_Shrink ItAr_Scroll_DeathToTheUndead ItAr_Scroll_InnosPray ItAr_Scroll_SummonSkeletons ItAr_Scroll_SummonGolem ItAr_Scroll_SummonDemon ItAr_Scroll_SummonArmyOfDarkness ItAr_Scroll_TransformMeatbug ItAr_Scroll_TransformBloodfly ItAr_Scroll_TransformMolerat ItAr_Scroll_TransformScavenger ItAr_Scroll_TransformWolf ItAr_Scroll_TransformBiter ItAr_Scroll_TransformLizard ItAr_Scroll_TransformFireLizard ItAr_Scroll_TransformSnapper ItAr_Scroll_TransformRazor ItAr_Scroll_TransformBloodhound ItAr_Scroll_TransformOrcDog ItAr_Scroll_TransformLurker ItAr_Scroll_TransformMinecrawler ItAr_Scroll_TransformHarpy ItAr_Scroll_TransformSwampshark ItAr_Scroll_TransformShadowbeast" },
    { "Melee weapons", true, 1, "ItMw_1H_Axe_01 ItMw_1H_Axe_02 ItMw_1H_Axe_03 ItMw_1H_Axe_Bran ItMw_1H_Axe_Cord ItMw_1H_Axe_Hatchet_01 ItMw_1H_Axe_Lares ItMw_1H_Axe_Old_01 ItMw_1H_Axe_Sickle_01 ItMw_1H_Axe_Silas ItMw_1H_Mace_01 ItMw_1H_Mace_02 ItMw_1H_Mace_03 ItMw_1H_Mace_04 ItMw_1H_Mace_Club_01 ItMw_1H_Mace_Fortuno ItMw_1H_Mace_Lester ItMw_1H_Mace_Light_01 ItMw_1H_Mace_Nailmace_01 ItMw_1H_Mace_Namib ItMw_1H_Mace_Orun ItMw_1H_Mace_Poker_01 ItMw_1H_Mace_Sledgehammer_01 ItMw_1H_Mace_War_01 ItMw_1H_Mace_War_02 ItMw_1H_Mace_War_03 ItMw_1H_Mace_Warhammer_01 ItMw_1H_Mace_Warhammer_02 ItMw_1H_Mace_Warhammer_03 ItMw_1H_Sword_01 ItMw_1H_Sword_02 ItMw_1H_Sword_03 ItMw_1H_Sword_04 ItMw_1H_Sword_05 ItMw_1H_Sword_05_Darrion ItMw_1H_Sword_Arto ItMw_1H_Sword_Bastard_01 ItMw_1H_Sword_Bastard_02 ItMw_1H_Sword_Bastard_03 ItMw_1H_Sword_Bastard_04 ItMw_1H_Sword_Broad_01 ItMw_1H_Sword_Broad_02 ItMw_1H_Sword_Broad_03 ItMw_1H_Sword_Broad_04 ItMw_1H_Sword_Kalom ItMw_1H_Sword_Lightguard_01 ItMw_1H_Sword_Long_01 ItMw_1H_Sword_Long_02 ItMw_1H_Sword_Long_03 ItMw_1H_Sword_Long_04 ItMw_1H_Sword_Long_05 ItMw_1H_Sword_Old_01 ItMw_1H_Sword_Old_02 ItMw_1H_Sword_Paw ItMw_1H_Sword_Raven ItMw_1H_Sword_Scar ItMw_1H_Sword_Scythe_01 ItMw_1H_Sword_Short_01 ItMw_1H_Sword_Short_02 ItMw_1H_Sword_Short_03 ItMw_1H_Sword_Short_04 ItMw_1H_Sword_Short_05 ItMw_1H_Sword_Whistler ItMw_2H_Axe_Gorn ItMw_2H_Axe_Heavy_01 ItMw_2H_Axe_Heavy_02 ItMw_2H_Axe_Heavy_03 ItMw_2H_Axe_Heavy_04 ItMw_2H_Axe_Lee ItMw_2H_Axe_Light_01 ItMw_2H_Axe_Light_02 ItMw_2H_Axe_Light_03 ItMw_2H_Axe_Old_01 ItMw_2H_Axe_Old_02 ItMw_2H_Axe_Old_03 ItMw_2H_Axe_Orc_01 ItMw_2H_Axe_Orc_02 ItMw_2H_Axe_Orc_03 ItMw_2H_Axe_Orc_04 ItMw_2H_Axe_Orik ItMw_2H_Axe_Pickaxe ItMw_2H_Axe_Torlof ItMw_2H_Mace_Orc_01 ItMw_2H_Staff_02 ItMw_2H_Staff_Scepter ItMw_2H_Staff_Ulumulu ItMw_2H_Sword_01 ItMw_2H_Sword_02 ItMw_2H_Sword_03 ItMw_2H_Sword_Beliar ItMw_2H_Sword_Heavy_01 ItMw_2H_Sword_Heavy_02 ItMw_2H_Sword_Heavy_03 ItMw_2H_Sword_Heavy_04 ItMw_2H_Sword_Innos ItMw_2H_Sword_Light_01 ItMw_2H_Sword_Light_02 ItMw_2H_Sword_Light_03 ItMw_2H_Sword_Light_04 ItMw_2H_Sword_Light_05 ItMw_2H_Sword_Old_01 ItMw_2H_Sword_Orc_01 ItMw_2H_Sword_Thorus ItMw_2H_Sword_Uriziel_01 ItMw_2H_Sword_Uriziel_02 ItMw_2H_Sword_Uriziel_03 ItMw_2H_Sword_Wind" },
    { "Ranged weapons", true, 1, "ItRw_Bow_Diego ItRw_Bow_Long_01 ItRw_Bow_Long_02 ItRw_Bow_Long_03 ItRw_Bow_Long_04 ItRw_Bow_Long_05 ItRw_Bow_Long_06 ItRw_Bow_Long_07 ItRw_Bow_Long_08 ItRw_Bow_Long_09 ItRw_Bow_Long_10 ItRw_Bow_Long_11 ItRw_Bow_Long_12 ItRw_Bow_Small_01 ItRw_Bow_Small_02 ItRw_Bow_Small_03 ItRw_Bow_Small_04 ItRw_Bow_Small_05 ItRw_Bow_War_01 ItRw_Bow_War_02 ItRw_Bow_War_03 ItRw_Bow_War_04 ItRw_Bow_War_05 ItRw_Bow_Wolf ItRw_Crossbow_01 ItRw_Crossbow_02 ItRw_Crossbow_03 ItRw_Crossbow_04" },
    { "Armours", true, 1, "Vlk_Armor_L Vlk_Armor_M Stt_Armor Grd_Armor Ebr_Armor_M Ebr_Armor_H_01 Ebr_Armor_H_02 Sfb_Armor_L Org_Armor Sld_Armor Ore_Armor_M Ore_Armor_H Kdw_Armor_L Kdw_Armor_H Kdf_Armor_L Kdf_Armor_H Nov_Armor Tpl_Armor Gur_Armor_M Gur_Armor_H Dmb_Armor_M Crw_Armor_H Law_Armor" },
    { "Maps", true, 1, "ItWr_Map_World ItWr_Map_WorldComplete ItWr_Map_OldCamp ItWr_Map_NewCamp ItWr_Map_SwampCamp ItWr_Map_OldMine ItWr_Map_OldMineSC ItWr_Map_Orc ItWr_Map_Temple ItWr_Map_Cliff ItWr_Map_Lighthouse ItWr_Map_Focus" },
    { "Animal trophies", true, 5, "ItAt_Biter_01 ItAt_Biter_02 ItAt_Biter_03 ItAt_Bloodfly_01 ItAt_Bloodfly_02 ItAt_Bloodfly_03 ItAt_Bloodhound_01 ItAt_Bloodhound_02 ItAt_Crawler_01 ItAt_Crawler_02 ItAt_Crawlerqueen ItAt_Damlurker_01 ItAt_Firegolem_01 ItAt_Firegolem_02 ItAt_Firelizard_01 ItAt_Firelizard_02 ItAt_Firelizard_03 ItAt_Firelizard_04 ItAt_Firelizard_05 ItAt_Harpy_01 ItAt_Harpy_02 ItAt_Icegolem_01 ItAt_Icegolem_02 ItAt_Lizard_01 ItAt_Lizard_02 ItAt_Lizard_03 ItAt_Lurker_01 ItAt_Lurker_02 ItAt_Lurker_03 ItAt_Meatbug_01 ItAt_Minecrawlerqueen_01 ItAt_Orcdog_01 ItAt_Orcdog_02 ItAt_Razor_01 ItAt_Razor_02 ItAt_Scavenger_01 ItAt_Scavenger_02 ItAt_Shadow_01 ItAt_Shadow_02 ItAt_Shadow_03 ItAt_Shadow_04 ItAt_Shadow_05 ItAt_Shadow_06 ItAt_Snapper_01 ItAt_Snapper_02 ItAt_Stonegolem_01 ItAt_Stonegolem_02 ItAt_Swampshark_01 ItAt_Swampshark_02 ItAt_Swampshark_03 ItAt_Swampshark_04 ItAt_Teeth_01 ItAt_Troll_01 ItAt_Troll_02 ItAt_Troll_03 ItAt_Wolf_01 ItAt_Wolf_02 ItAt_Wolf_03" },
    { "Rings and amulets", true, 1, "ItAt_Amulet_Dexterity_01 ItAt_Amulet_Dexterity_02 ItAt_Amulet_Enlight ItAt_Amulet_Fire ItAt_Amulet_Life ItAt_Amulet_Magic_01 ItAt_Amulet_Magic_02 ItAt_Amulet_Magicfire ItAt_Amulet_Power ItAt_Amulet_Projectile ItAt_Amulet_Protection ItAt_Amulet_Ranged ItAt_Amulet_Strong_01 ItAt_Amulet_Strong_02 ItAt_Amulet_Weapon ItAt_Ring_Enlight ItAt_Ring_Fire_01 ItAt_Ring_Fire_02 ItAt_Ring_Life_01 ItAt_Ring_Life_02 ItAt_Ring_Magic_01 ItAt_Ring_Magic_02 ItAt_Ring_Magic_03 ItAt_Ring_Magicfire_01 ItAt_Ring_Magicfire_02 ItAt_Ring_Power ItAt_Ring_Projectile_01 ItAt_Ring_Projectile_02 ItAt_Ring_Ranged_01 ItAt_Ring_Ranged_02 ItAt_Ring_Skill_01 ItAt_Ring_Skill_02 ItAt_Ring_Strong_01 ItAt_Ring_Strong_02 ItAt_Ring_Total_01 ItAt_Ring_Total_02 ItAt_Ring_Weapon_01 ItAt_Ring_Weapon_02" },
    { "Smithing materials", true, 10, "ItMi_Smith_Iron ItMi_Smith_Steel ItMi_Smith_Gold ItMi_Smith_Ironwood ItMi_Smith_Oak ItMi_Smith_Willow ItMi_Smith_Petrifiedwood ItMi_Smith_Leatherstraps ItMi_Smith_Obsidian ItMi_Smith_Ruby ItMi_Smith_Swordraw" },
    { "Alchemy ingredients", true, 10, "ItMi_Alchemy_Flask ItMi_Alchemy_Alcohol_01 ItMi_Alchemy_Moleratlubric_01 ItMi_Alchemy_Quicksilver_01 ItMi_Alchemy_Salt_01 ItMi_Alchemy_Sulphur_01 ItMi_Alchemy_Syranoil_01 ItMi_Inscription_Parchment ItMi_Plants_Swampherb_01 ItMi_Joint_01 ItMi_Joint_02 ItMi_Joint_03" },
    { "Plants", true, 10, "ItFo_Plants_Berrys_01 ItFo_Plants_Bloodwood_01 ItFo_Plants_Coral ItFo_Plants_Darkshade ItFo_Plants_Dewleaf ItFo_Plants_Duskbell ItFo_Plants_Flameberry_01 ItFo_Plants_Herb_01 ItFo_Plants_Herb_02 ItFo_Plants_Herb_03 ItFo_Plants_Lobelia ItFo_Plants_Mistcap ItFo_Plants_Mountainmoss_01 ItFo_Plants_Mountainmoss_02 ItFo_Plants_Mushroom_01 ItFo_Plants_Mushroom_02 ItFo_Plants_Nightshadow_01 ItFo_Plants_Nightshadow_02 ItFo_Plants_Orcherb_01 ItFo_Plants_Orcherb_02 ItFo_Plants_OrcSpore ItFo_Plants_Ravenherb_01 ItFo_Plants_Ravenherb_02 ItFo_Plants_Seraphis_01 ItFo_Plants_Siren ItFo_Plants_Stoneroot_01 ItFo_Plants_Stoneroot_02 ItFo_Plants_Trollbane ItFo_Plants_Velayis_01 ItFo_Plants_Widow" },
    { "Keys", true, 1, "ItKe_AbandonedGallery_01 ItKe_AbandonedMine_01 ItKe_BanditCell ItKe_Berg_01 ItKe_CaptainShip ItKe_Cavalorn_01 ItKe_CellarCages_01 ItKe_Dungeonkey ItKe_FireMagesRoom ItKe_FiskStorage ItKe_Focus_04 ItKe_Focus_05 ItKe_Freemine ItKe_Gomez_01 ItKe_GomezCastleMaster ItKe_GraveyardLever ItKe_Kalom_01 ItKe_LeeDoor ItKe_LootCage_01 ItKe_MerchantCellarDoor ItKe_Om_02 ItKe_Om_03 ItKe_OrcGraveyard ItKe_OrcGraveyardPiece_01 ItKe_OrcGraveyardPiece_02 ItKe_Quentin_01 ItKe_RavenTower ItKe_Ricelord_01 ItKe_Smith_01 ItKe_Storage_01 ItKe_Sunkentower ItKe_TavernDoor ItKe_Tower_01" },
    { "Quest items", false, 1, "ItMs_Focus_01 ItMs_Focus_02 ItMs_Focus_03 ItMs_Focus_04 ItMs_Focus_05 ItMs_Uriziel ItMi_UrizielGem_01 ItMi_UrizielGem_02 ItMi_UrizielGem_03 ItMi_UrizielGem_04 ItMi_UrizielGem_05 ItMs_SunkenTowerStone_01 ItMs_SunkenTowerStone_02 ItMs_StoneSketch ItMs_Ashes ItMs_Axe_Bran ItMs_Book_Innos ItMs_Book_WaterMages ItMs_Demonprank ItMs_DraxHunterKnife ItMs_ExplosionBarrel ItMs_ExplosionScroll ItMs_FakeDiggerClothes ItMs_Lightbringer ItMs_Remedy ItMs_ScavengerWhistle ItMs_Spellblade ItMs_Timeblade ItMs_Winch ItMs_Worldsplitter ItMi_Stuff_Gearwheel_01 ItMi_Stuff_Idolsleeper_01 ItMi_Specialjoint ItMs_Scroll_AbandonedGuy ItMs_Scroll_InExtremo ItMs_Scroll_LoveInterest ItMs_Scroll_LoveInterest_2 ItMs_Scroll_LoveStoryFogTower ItMs_Scroll_LoveStoryWomen ItMs_Scroll_OldRecipe ItMs_Scroll_PaintersCave ItMs_Scroll_SerialKiller ItMs_Scroll_SyraRecipe ItMs_Scroll_ToyMaker ItMs_Scroll_WeaponDesign ItMs_Scroll_WomensRevenge" },
};
struct QuickItem { const char* label; const char* code; int count; };
constexpr QuickItem QUICK_ITEMS[] = {
    { "Ore x100", "ItMi_Orenugget", 100 },
    { "Ore x1000", "ItMi_Orenugget", 1000 },
    { "Lockpicks x10", "ItKe_Lockpick", 10 },
    { "Healing potions x5", "ItFo_Potion_Health_03", 5 },
    { "Mana potions x5", "ItFo_Potion_Mana_03", 5 },
    { "Speed potions x3", "ItFo_Potion_Haste_03", 3 },
    { "Arrows x50", "ItAm_Arrow", 50 },
    { "Bolts x50", "ItAm_Bolt", 50 },
    { "Torches x5", "ItMw_1H_Torch", 5 },
    { "Strength elixir", "ItFo_Potion_Strength_03", 1 },
    { "Dexterity elixir", "ItFo_Potion_Dex_03", 1 },
    { "Elixir of life (max HP)", "ItFo_Potion_Health_Perma_03", 1 },
    { "Elixir of spirit (max MP)", "ItFo_Potion_Mana_Perma_03", 1 },
};
// The chain each skill of SKILLS belongs to (levels of one skill; a higher level replaces a lower one), "" for none.
constexpr const char* SKILL_CHAINS[] = {
    "", // Acrobatics
    "", // Sneak
    "", // Diving
    "", // Wall climbing
    "", // Riding
    "", // Scavenging
    "Onehanded", // One-handed: trained
    "Onehanded", // One-handed: master
    "Twohanded", // Two-handed: trained
    "Twohanded", // Two-handed: master
    "Fists", // Fists: trained
    "Fists", // Fists: master
    "Orcweapons", // Orc weapons: trained
    "Orcweapons", // Orc weapons: master
    "Bow", // Bow: trained
    "Bow", // Bow: master
    "Crossbow", // Crossbow: trained
    "Crossbow", // Crossbow: master
    "Magic", // Magic: circle 1
    "Magic", // Magic: circle 2
    "Magic", // Magic: circle 3
    "Magic", // Magic: circle 4
    "Magic", // Magic: circle 5
    "Magic", // Magic: circle 6
    "Lockpicking", // Lockpicking: skilled
    "Lockpicking", // Lockpicking: master
    "Pickpocketing", // Pickpocketing: skilled
    "Pickpocketing", // Pickpocketing: master
    "Mining", // Mining: skilled
    "Mining", // Mining: master
    "Orcish", // Orcish: skilled
    "Orcish", // Orcish: master
    "", // Alchemy
    "", // Scroll inscription
    "Smithing", // Smithing: trained
    "Smithing", // Smithing: master
    "", // Hunting: teeth
    "", // Hunting: claws
    "", // Hunting: fur
    "", // Hunting: skin
    "", // Hunting: reptile skin
    "", // Hunting: stings
    "", // Hunting: bloodfly stings
    "", // Hunting: organs
    "", // Hunting: fins
    "", // Hunting: secretion
    "", // Hunting: spines
    "", // Hunting: scutes
    "", // Hunting: scutes master
    "", // Hunting: minecrawler plates
    "", // Hunting: minecrawler mandibles
    "", // Hunting: shadowbeast horn
    "", // Hunting: troll horn
    "", // Hunting: swampshark skin
    "", // Hunting: swampshark teeth
    "", // Hunting: fire tongue
    "", // Hunting: skull armour
    "", // Hunting: Ulu-Mulu
};
