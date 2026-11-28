using System;
using System.Collections.Generic;
using System.Reflection;
using Nosebleed.Pancake.DungeonEnvironment;
using Nosebleed.Pancake.GameConfig;
using Nosebleed.Pancake.GameConfig.Relics;
using Nosebleed.Pancake.Managers;
using Nosebleed.Pancake.Metrics;
using Nosebleed.Pancake.Modal;
using Nosebleed.Pancake.Models;

namespace TrainerModule
{
    // CheckInterop's game part (the check itself is shared: src\Games\Il2Cpp\InteropCheck.cs).
    internal static partial class InteropCheck
    {
        // As the mod's Patches.Apply under TRAINER (kept in step by VC_CheckInterop_CoversCheatsAndPatches): the methods it
        // patches by name, every overload (it patches all GetCardCostTypeManaCost and CalculateCappedOverkillCoins ones).
        internal static partial IEnumerable<MethodBase> PatchTargets()
        {
            var named = new (Type type, string name)[]
            {
                (typeof(PlayerModel), "ResolveDamage"),
                (typeof(PlayerModel), "CheckHealthForDeath"),
                (typeof(PlayerModel), "AddXp"),
                (typeof(PlayerModel), "SubtractCoins"),
                (typeof(EnemyModel), "ResolveDamage"),
                (typeof(TreasureChestManager), "GetWeightedRandomChestIndex"),
                (typeof(ChooseCardModal), "SetRewardChoices"),
                (typeof(TimeManager), "LateUpdate"),
                (typeof(ArcanaModel), "TryApplyArcana_ChainLink"),
                (typeof(CardModel), "GetCardCostTypeManaCost"),
                (typeof(RelicConfig), "IsUnlockedAndEnabled"),
                (typeof(DungeonConfig), "get_AllowBombaInfernale"),
                (typeof(MetricsManager), "GetLongMetricValue"),
                (typeof(GlobalConfig.OverkillConfig), "CalculateCappedOverkillCoins"),
            };
            foreach (var (type, name) in named)
                foreach (var m in type.GetMethods(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                    if (m.Name == name) yield return m;
        }
    }
}
