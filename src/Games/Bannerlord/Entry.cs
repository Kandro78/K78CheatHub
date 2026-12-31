using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using BannerlordCheatMenu;
using HarmonyLib;
using TaleWorlds.CampaignSystem;
using TaleWorlds.Core;
using TaleWorlds.InputSystem;
using TaleWorlds.MountAndBlade;
using Trainer.Core;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // Called by the bootstrap through ExecuteInDefaultAppDomain (static int M(string)).
    // Runs the Bannerlord Cheat Menu's own code in a game without the mod: its model wrappers, its mission behaviour,
    // its per-tick upkeep and its menu rows, without its Gauntlet menu, settings file or log file.
    public static class Entry
    {
        static Host? host;
        static PipeServer? pipe;
        static readonly object ListenerOwner = new object(); // owner of the CampaignEvents listeners (the mod uses its SubModule)
        static float campaignTimer;
        static float? appliedFastForward; // as SubModule: only a change of the setting is written

        public static int Start(string pipeName) =>
            ModuleCommon.Start("trainerapp.bannerlord", pipeName, Build);

        static Host Build(Harmony harmony, string pipeName)
        {
            // The mod enabled in the launcher would add every wrapper and behaviour twice.
            if (AppDomain.CurrentDomain.GetAssemblies().Any(a => a.GetName().Name == "BannerlordCheatMenu"))
                throw new InvalidOperationException("the Bannerlord Cheat Menu mod is enabled in this game; untick it in the launcher");

            CheatSettings.Load(); // no-op under TRAINER: the settings stay at their defaults, in memory
            var tabs = CheatCatalog.Build();
            // Settings tab: the mod's menu key, map button, pause and achievement switches, and Reset All, which the app's
            // own disconnect and Reset replace
            tabs.RemoveAll(t => t.Name == Loc.T("{=bcm_tab_settings}Settings"));
            var rows = Recorder.Rows(tabs);

            pipe = new PipeServer(pipeName, m => host?.Enqueue(m));
            host = new Host(rows, new BannerlordGameState(), harmony, m => pipe.Send(m), "Bannerlord", GameVersion());
            host.Init();
            new Lifecycle(OnCampaign, OnMission, Tick,
                () => Campaign.Current?.Models != null ? Campaign.Current : null,
                () => Mission.Current).Attach(harmony);
            pipe.Start();
            Log("started, pipe " + pipeName + ", " + rows.Count + " rows");
            return host;
        }

        // The mod's OnGameStart (models) and OnGameInitializationFinished, minus AchievementFix and the "press Insert" note.
        static void OnCampaign()
        {
            appliedFastForward = null; // the game resets SpeedUpMultiplier to x4 on every load
            BrokenTroopRepair.Apply();
            CheatPickers.ResetAll();
            CheatActions.ClearEscapedPrisoners();
            CheatMissionBehavior.ClearKeptGear();
            CheatActions.OnCampaignLoaded();
            // Not saved with the campaign, so a save never depends on the trainer
            CampaignEvents.DailyTickEvent.AddNonSerializedListener(ListenerOwner, CheatActions.GrowChildren);
            CampaignEvents.DailyTickEvent.AddNonSerializedListener(ListenerOwner, CheatActions.TopUpTavernWanderers);
            CampaignEvents.HeroPrisonerReleased.AddNonSerializedListener(ListenerOwner, CheatActions.OnPrisonerReleased);
            CampaignEvents.CrimeRatingChanged.AddNonSerializedListener(ListenerOwner, CheatActions.OnCrimeRatingChanged);
            CampaignEvents.HeroRelationChanged.AddNonSerializedListener(ListenerOwner, CheatActions.OnHeroRelationChanged);
            CampaignEvents.ConversationEnded.AddNonSerializedListener(ListenerOwner, CheatActions.OnConversationEnded);
            CampaignEvents.OnGameLoadFinishedEvent.AddNonSerializedListener(ListenerOwner, StoryCompanions.OnGameLoadFinished);
            CampaignEvents.OnBeforeSaveEvent.AddNonSerializedListener(ListenerOwner, CheatActions.OnBeforeSave);
            CampaignEvents.OnCollectLootsItemsEvent.AddNonSerializedListener(ListenerOwner, CheatMissionBehavior.OnCollectLoot);
            // Last, so a model that fails to wrap can't keep the listeners above from being added
            int wrapped = ModelWrap.EnsureOnTop(Campaign.Current.Models, CheatModels.Wrappers());
            if (MissionGameModels.Current != null) wrapped += ModelWrap.EnsureOnTop(MissionGameModels.Current, CheatDamageModel.Wrappers());
            Log("campaign: " + wrapped + " models wrapped");
        }

        static void OnMission(object mission)
        {
            if (MissionGameModels.Current != null) ModelWrap.EnsureOnTop(MissionGameModels.Current, CheatDamageModel.Wrappers());
            ((Mission)mission).AddMissionBehavior(new CheatMissionBehavior());
        }

        // The mod's OnApplicationTick minus the menu key, the map button and AchievementFix, then the host.
        static void Tick(float dt)
        {
            try
            {
                StaleDialogFix.Tick(dt);
                if (CheatActions.InCampaign)
                {
                    CheatActions.StartPendingTalk();
                    CheatActions.UnlockBarterOffer();
                    CheatActions.SkipTimeTick();
                }
                campaignTimer += dt;
                if (campaignTimer > 0.25f && CheatActions.InCampaign)
                {
                    campaignTimer = 0f;
                    if (CheatSettings.UnlimitedSmithingStamina) CheatActions.KeepSmithingStaminaFull();
                    CheatActions.ApplyWorldSwitches();
                    CheatActions.RecaptureEscapedPrisoners();
                    ApplyFastForwardSpeed();
                }
            }
            catch (Exception e) { LogOnce("tick failed: " + e); }
            host?.Tick();
        }

        // SubModule.ApplyFastForwardSpeed, unchanged.
        static void ApplyFastForwardSpeed()
        {
            float wanted = CheatSettings.FastForwardSpeed;
            if (appliedFastForward == null ? Math.Abs(wanted - 4f) > 0.01f : Math.Abs(wanted - appliedFastForward.Value) > 0.01f)
            {
                Campaign.Current.SpeedUpMultiplier = wanted;
                BetterTimeCompat.SetFastForward(wanted);
            }
            appliedFastForward = wanted;
        }

        // The Items tab: every item the mod's browser shows, searched with the app's filter box.
        internal static Row ItemRow()
        {
            var r = new Row(Kind.List, "Item");
            r.Info.Verbs = new[] { "Give 1", "Give 10", "Give 100", "Give 1 Fine", "Give 1 Masterwork", "Give 1 Legendary" };
            r.Tip = r.Info.Tip = "Puts the item in your inventory, normal or in a better quality (weapons, armour and horses).";
            var items = new Dictionary<string, ItemObject>();
            r.Source = _ =>
            {
                items.Clear();
                if (!CheatActions.InCampaign) return new string[0];
                foreach (var i in CheatActions.AllItems()) items[i.StringId] = i;
                return items.Values.Select(i => i.StringId + "\t" + i.Name + " (" + i.Type + ", tier " + ((int)i.Tier + 1) + ")").ToArray();
            };
            r.Run = (v, a, k) =>
            {
                int verb = Recorder.Verb(v, 6);
                int amount = verb < 3 ? new[] { 1, 10, 100 }[verb] : 1;
                ItemQuality? quality = verb < 3 ? (ItemQuality?)null : new[] { ItemQuality.Fine, ItemQuality.Masterwork, ItemQuality.Legendary }[verb - 3];
                if (!CheatActions.InCampaign) throw new InvalidOperationException(Recorder.Hint);
                if (k == null) throw new ArgumentException("pick an item first");
                if (!items.TryGetValue(k, out var item)) throw new InvalidOperationException("the list changed, pick the item again");
                return Recorder.Said(() => CheatActions.AddItem(item, amount, quality));
            };
            return r;
        }

        static string GameVersion()
        {
            try
            {
                var xml = File.ReadAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Version.xml"));
                return Regex.Match(xml, "Singleplayer Value=\"v?([^\"]+)\"").Groups[1].Value;
            }
            catch (IOException) { return "?"; }
        }

        public static void LogOnce(string line) => ModuleCommon.LogOnce(line);
        public static void Log(string line) => ModuleCommon.Log(line);
    }

    class BannerlordGameState : IGameState
    {
        public int NetMode => GameNetwork.IsSessionActive ? 1 : 0;
        public bool GameMenu => Game.Current == null; // main menu; campaign-only rows check the campaign themselves
        static readonly int Pid = Process.GetCurrentProcess().Id;
        public bool Foreground => Win32Key.Foreground(Pid);
        public bool KeyDown(string key) => Enum.TryParse<InputKey>(key, true, out var k) && Input.IsKeyDown(k);
    }
}

namespace BannerlordCheatMenu
{
    // Stand-in for the mod's CheatLog.cs (left out: it writes the mod's real log in Documents): the module's log instead.
    internal static class CheatLog
    {
        public static void Write(string message) => TrainerModule.Entry.Log("mod: " + message);
        public static void WriteOnce(string message) => TrainerModule.Entry.LogOnce("mod: " + message);
    }

    // Stand-in for the mod's menu layer (left out): there is no in-game menu to close before Talk.
    internal static class CheatMenuLayer
    {
        public static bool IsOpen => false;
        public static void Close() { }
    }
}
