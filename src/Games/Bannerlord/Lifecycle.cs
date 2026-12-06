using System;
using System.Reflection;
using HarmonyLib;

namespace TrainerModule
{
    // Stands in for the mod's SubModule callbacks, which the game only calls on an installed module.
    // Targets (game 1.5.7):
    //   Campaign.OnInitialize: ends with GameManager.OnGameInitializationFinished, where the mod's own callback runs
    //     (decompiled-156\TaleWorlds.CampaignSystem\TaleWorlds.CampaignSystem\Campaign.cs:1385, call at 1471).
    //   Mission.AfterStart: calls OnMissionBehaviorInitialize on every submodule after the behaviours' OnBehaviorInitialize
    //     (not in decompiled-156; read with ILSpy in the 1.5.7 TaleWorlds.MountAndBlade.dll). A prefix adds the behaviour
    //     before that loop, so it also gets OnBehaviorInitialize, EarlyStart and AfterStart.
    //   Module.OnApplicationTick(float): calls OnApplicationTick on every submodule (same DLL, ILSpy).
    public class Lifecycle
    {
        static Lifecycle? active; // Harmony patches are static
        readonly Action onCampaign;
        readonly Action<object> onMission;
        readonly Action<float> tick;
        readonly Func<object?> campaign;
        readonly Func<object?>? mission;
        object? last;
        object? lastMission;

        // campaign: the running campaign once its models exist, else null; mission: the running mission if any.
        public Lifecycle(Action onCampaign, Action<object> onMission, Action<float> tick, Func<object?> campaign, Func<object?>? mission = null)
        {
            this.onCampaign = onCampaign; this.onMission = onMission; this.tick = tick; this.campaign = campaign; this.mission = mission;
        }

        public void Attach(Harmony h)
        {
            active = this;
            Hook(h, typeof(TaleWorlds.CampaignSystem.Campaign), "OnInitialize", null, nameof(AfterCampaignInit));
            Hook(h, typeof(TaleWorlds.MountAndBlade.Mission), "AfterStart", nameof(BeforeMissionStart), null);
            Hook(h, typeof(TaleWorlds.MountAndBlade.Module), "OnApplicationTick", null, nameof(AfterAppTick));
        }

        // A target that moved in a game update: logged, that hook stays off, the rest of the module works.
        static void Hook(Harmony h, Type type, string method, string? prefix, string? postfix)
        {
            MethodInfo? target = AccessTools.DeclaredMethod(type, method);
            if (target == null) { Entry.Log("hook not found, disabled: " + type.Name + "." + method); return; }
            h.Patch(target,
                prefix: prefix == null ? null : new HarmonyMethod(typeof(Lifecycle), prefix),
                postfix: postfix == null ? null : new HarmonyMethod(typeof(Lifecycle), postfix));
        }

        // Also run every tick: catches a campaign or battle loaded before the module started, or one the load hook missed.
        public void OnConnect()
        {
            CampaignLoaded();
            if (mission?.Invoke() is { } m) MissionLoaded(m);
        }

        // At most once per campaign object; remembered before running, so a failure isn't retried every frame.
        internal void CampaignLoaded()
        {
            var c = campaign();
            if (c == null || ReferenceEquals(c, last)) return;
            last = c;
            onCampaign();
        }

        internal void MissionLoaded(object m)
        {
            if (ReferenceEquals(m, lastMission)) return;
            lastMission = m;
            onMission(m);
        }

        static void AfterCampaignInit() => Guard("campaign", () => active?.CampaignLoaded());
        static void BeforeMissionStart(object __instance) => Guard("mission", () => active?.MissionLoaded(__instance));

        static void AfterAppTick(float dt) => Guard("tick", () =>
        {
            active?.OnConnect();
            active?.tick(dt);
        });

        static void Guard(string what, Action a)
        {
            try { a(); }
            catch (Exception e) { Entry.LogOnce(what + ": " + e); } // the game keeps running
        }
    }
}
