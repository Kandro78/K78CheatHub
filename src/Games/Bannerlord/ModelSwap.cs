using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using HarmonyLib;
using TaleWorlds.CampaignSystem;
using TaleWorlds.Core;

namespace TrainerModule
{
    // The mod adds its model wrappers through CampaignGameStarter.AddModel while a campaign starts; the trainer arrives
    // later, so it does what GameModels does at that point (GetGameModel<T>: the last model of type T in _gameModels wins):
    // wrap the current model, append the wrapper, and point the typed property at it.
    // Checked in decompiled-156: game code reads Campaign.Current.Models.X on each use; the only cached value is
    // LordPartyComponent._wagePaymentLimit (PartyWageModel.MaxWagePaymentLimit, read once per party).
    public static class ModelSwap
    {
        public static int Apply(GameModels models, IEnumerable<GameModel> wrappers)
        {
            var list = (IList)AccessTools.Field(typeof(GameModelsManager), "_gameModels").GetValue(models);
            int swapped = 0;
            foreach (var wrapper in wrappers)
            {
                try { if (Swap(models, list, wrapper)) swapped++; }
                catch (Exception e) { Entry.Log("model swap failed for " + wrapper.GetType().Name + ": " + e); } // the others still go in
            }
            return swapped;
        }

        static bool Swap(GameModels models, IList list, GameModel wrapper)
        {
            var type = wrapper.GetType();
            if (list.Cast<object>().Any(m => m.GetType() == type)) return false; // already in this campaign
            var modelType = ModelType(type);
            var props = typeof(GameModels).GetProperties().Where(p => p.PropertyType == modelType).ToArray();
            if (modelType == null || props.Length == 0) { Entry.Log("model swap: no GameModels property for " + type.Name); return false; }
            type.GetMethod("Initialize", new[] { modelType }).Invoke(wrapper, new[] { props[0].GetValue(models) });
            list.Add(wrapper);
            foreach (var p in props) AccessTools.Field(typeof(GameModels), "<" + p.Name + ">k__BackingField").SetValue(models, wrapper);
            return true;
        }

        // T of the MBGameModel<T> the wrapper derives from.
        static Type? ModelType(Type t)
        {
            for (; t != null; t = t.BaseType)
                if (t.IsGenericType && t.GetGenericTypeDefinition() == typeof(MBGameModel<>)) return t.GetGenericArguments()[0];
            return null;
        }
    }
}
