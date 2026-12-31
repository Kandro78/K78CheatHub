using System;
using System.Collections.Generic;
using System.Reflection;
using Awaken.TG.Debugging.Cheats;
using Awaken.TG.Main.Character;
using Awaken.TG.Main.Crafting;
using Awaken.TG.Main.Fights.Factions.Crimes;
using Awaken.TG.Main.Heroes;
using Awaken.TG.Main.Heroes.CharacterSheet.Map;
using Awaken.TG.Main.Heroes.Items;
using Awaken.TG.Main.Saving;

namespace TrainerModule
{
    internal static partial class InteropCheck
    {
        internal static partial IEnumerable<MethodBase> PatchTargets()
        {
            var named = new (Type type, string name)[]
            {
                (typeof(HealthElement), "OnDamage"),
                (typeof(CheatController), nameof(CheatController.CheatsEnabled)),
                (typeof(LoadSave), nameof(LoadSave.Save)),
                (typeof(LoadSave), nameof(LoadSave.CanPlayerSave)),
                (typeof(LoadSave), nameof(LoadSave.HeroStateAllowsSave)),
                (typeof(MapSceneUI), nameof(MapSceneUI.PointingTo)),
                (typeof(MapSceneUI), nameof(MapSceneUI.TryFastTravel)),
                (typeof(CraftingUtils), nameof(CraftingUtils.IsRecipeCraftable)),
                (typeof(ItemUtils), nameof(ItemUtils.DropHeroSimilarItems)),
                (typeof(Item), nameof(Item.DecrementQuantityWithoutNotification)),
                (typeof(Item), nameof(Item.ChangeQuantity)),
                (typeof(Awaken.TG.Main.Heroes.Stats.Observers.ProficiencyEventListener), "ArmorWeightScoreChangeCallback"),
                (typeof(ArmorWeight), "CalculateArmorWeight"),
                (typeof(ArmorWeight), "CalculateCurrentEquipmentWeight"),
                (typeof(HeroTweaks), "RefreshEncumbrance"),
                (typeof(CrimeUtils), nameof(CrimeUtils.TryCommitCrime)),
                (typeof(Hero), nameof(Hero.OnWyrdNightRepellerChanged)),
            };
            foreach (var (type, name) in named)
                foreach (var m in type.GetMethods(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                    if (m.Name == name) yield return m;
        }
    }
}
