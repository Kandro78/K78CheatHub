using System;
using System.Collections.Generic;
using System.Reflection;
using Awaken.TG.Debugging.Cheats;
using Awaken.TG.Main.Character;
using Awaken.TG.Main.Crafting;
using Awaken.TG.Main.Crafting.Slots;
using Awaken.TG.Main.Fights.Factions.Crimes;
using Awaken.TG.Main.Heroes.CharacterSheet.Map;
using Awaken.TG.Main.Heroes.Items;
using Awaken.TG.Main.Saving;
using Awaken.TG.Main.Wyrdnessing;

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
                (typeof(LoadSave), nameof(LoadSave.CanQuickSave)),
                (typeof(LoadSave), nameof(LoadSave.HeroStateAllowsSave)),
                (typeof(MapUI), "get_" + nameof(MapUI.FastTravelAllowed)),
                (typeof(CraftingUtils), nameof(CraftingUtils.IsRecipeCraftable)),
                (typeof(CraftingItem), nameof(CraftingItem.Drop)),
                (typeof(Item), nameof(Item.DecrementQuantity)),
                (typeof(CrimeUtils), nameof(CrimeUtils.TryCommitCrime)),
                (typeof(WyrdnessService), "InformOfRepellerStateChanged"),
            };
            foreach (var (type, name) in named)
                foreach (var m in type.GetMethods(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                    if (m.Name == name) yield return m;
        }
    }
}
