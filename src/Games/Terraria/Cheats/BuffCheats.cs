using System.Collections.Generic;
using System.Linq;
using Terraria;
using Terraria.ID;

namespace TrainerModule
{
    public static partial class Cheats
    {
        // One toggle per buff that a potion or flask gives, found in the game's item samples (filled at startup).
        static partial void AddBuffCheats(List<ICheat> list)
        {
            var buffs = ContentSamples.ItemsByType.Values
                .Where(it => CheatMath.IsPotionBuff(it.consumable, it.buffType, Main.debuff[it.buffType],
                    Main.vanityPet[it.buffType] || Main.lightPet[it.buffType], BuffID.Sets.IsFedState[it.buffType]))
                .Select(it => it.buffType).Distinct()
                .Select(b => (type: b, name: Lang.GetBuffName(b))).OrderBy(b => b.name);
            foreach (var (type, name) in buffs)
                list.Add(new ToggleCheat("buff-" + type, name, "Buffs", perFrame: p =>
                {
                    int i = p.FindBuffIndex(type);
                    if (i < 0) p.AddBuff(type, CheatMath.KeepBuff(0));
                    else p.buffTime[i] = CheatMath.KeepBuff(p.buffTime[i]);
                }));
        }
    }
}
