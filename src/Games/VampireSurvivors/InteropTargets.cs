using System;
using System.Collections.Generic;
using System.Reflection;
using VampireSurvivors;
using VampireSurvivors.Data;
using VampireSurvivors.Framework;
using VampireSurvivors.Objects;
using VampireSurvivors.Objects.Characters;

namespace TrainerModule
{
    // CheckInterop's game part (the check itself is shared: src\Games\Il2Cpp\InteropCheck.cs).
    internal static partial class InteropCheck
    {
        // As the mod's Patches.Apply (kept in step by VS_CheckInterop_CoversCheatsAndPatches): the methods it patches by name.
        internal static partial IEnumerable<MethodBase> PatchTargets()
        {
            var named = new (Type type, string name)[]
            {
                (typeof(PlayerOptions), "Initialize"),
                (typeof(EnemyController), "GetDamaged"),
                (typeof(EnemyController), "GetDamagedSpecial"),
                (typeof(CharacterController), "AddXp"),
                (typeof(PlayerOptions), "AddCoins"),
                (typeof(GameManager), "CanPlayQuickTreasureAnim"),
                (typeof(TreasureFactory), "GenerateNewPrizes"),
                (typeof(LevelUpFactory), "GetLevelUpPowerups"),
                (typeof(LevelUpFactory), "RerollLevelUpPowerUps"),
                (typeof(DataManager), "GetConvertedCharacterData"), // the mod's character editor (1.5.3)
                (typeof(VampireSurvivors.Objects.Projectiles.BloodGarlicProjectile), "OverrideWeaponData"), // Blood Garlic keeps its size under Pull pickups
            };
            foreach (var (type, name) in named)
                foreach (var m in type.GetMethods(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                    if (m.Name == name) yield return m;
            // The god-mode hooks: the same filter as Patches.Apply, over the player class and its subclasses.
            foreach (var type in typeof(CharacterController).Assembly.GetTypes())
            {
                if (type != typeof(CharacterController) && !type.IsSubclassOf(typeof(CharacterController))) continue;
                foreach (var m in type.GetMethods(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                    if ((m.Name == "GetDamaged" || m.Name == "TakeDamage" || m.Name == "GetDamagedByOwnWeapon")
                        && m.GetParameters().Length > 0 && m.GetParameters()[0].ParameterType == typeof(float))
                        yield return m;
            }
        }
    }
}
