using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Linq;
using HarmonyLib;
using Trainer.Core;

namespace TrainerModule
{
    // Game-independent core of the module. Enqueue is thread-safe (pipe thread);
    // everything else runs on the game thread through Tick.
    public class Host
    {
        readonly List<ICheat> cheats;
        readonly Dictionary<string, ICheat> byId;
        readonly IGameState game;
        readonly Harmony harmony;
        readonly Action<Message> send;
        readonly string gameName;
        readonly Func<string> version;
        readonly ConcurrentQueue<Message> inbox = new ConcurrentQueue<Message>();
        readonly HashSet<string> pendingNumbers = new HashSet<string>();
        readonly HashSet<string> applied = new HashSet<string>(); // toggles that have had Apply since their last Off
        Dictionary<string, string> hotkeys = new Dictionary<string, string>();
        readonly HashSet<string> keysHeld = new HashSet<string>();
        GuardState? lastState;

        public CheatTable Table { get; } = new CheatTable();

        // An app is connected (set from Tick, on the game thread).
        public bool Connected { get; private set; }

        // Handles message types the host doesn't know (debug-only probe in Debug builds); runs on the game thread.
        public Func<Message, Message?>? Extra;

        // Item names for the app's spawn search; read on the game thread when a client connects.
        public Func<string[]>? ItemNames;

        // Error text for actions outside a running game.
        public string NotRunningHint = "load a save first";

        public Host(IEnumerable<ICheat> cheats, IGameState game, Harmony harmony, Action<Message> send, string gameName, string version)
            : this(cheats, game, harmony, send, gameName, () => version) { }

        // version: read on the game thread for each hello (Unity's Application.version must not be read off it).
        public Host(IEnumerable<ICheat> cheats, IGameState game, Harmony harmony, Action<Message> send, string gameName, Func<string> version)
        {
            this.cheats = cheats.ToList();
            byId = this.cheats.ToDictionary(c => c.Info.Id);
            this.game = game; this.harmony = harmony; this.send = send;
            this.gameName = gameName; this.version = version;
        }

        public void Init()
        {
            foreach (var c in cheats)
            {
                Table.Add(c.Info);
                try { c.Patch(harmony); }
                catch (Exception e) { Table.MarkBroken(c.Info.Id, e.GetType().Name + ": " + e.Message); }
            }
        }

        public void Enqueue(Message m) => inbox.Enqueue(m);

        public void Tick()
        {
            var state = Guard.Evaluate(game.NetMode, game.GameMenu);
            while (inbox.TryDequeue(out var m)) Handle(m, state);

            if (state != lastState)
            {
                if (state != GuardState.Running) SwitchOffApplied();
                lastState = state;
                send(new Message { Type = "paused", Text = state.ToString() });
                if (state == GuardState.Running) ReportGameValues();
            }

            PollHotkeys(state);
            if (state != GuardState.Running) return;

            foreach (var id in pendingNumbers.ToList())
            {
                pendingNumbers.Remove(id);
                if (!Table.Get(id).Broken) Run(byId[id], Table.Get(id).Value, null); // its read may have broken it meanwhile
            }
            foreach (var info in Table.ActiveToggles)
            {
                Run(byId[info.Id], 1, null);
                if (!info.Broken) applied.Add(info.Id); // a broken Apply gets no Off
            }
        }

        void Handle(Message m, GuardState state)
        {
            switch (m.Type)
            {
                case "connected":
                    send(new Message { Type = "hello", Game = gameName, Version = version(), Cheats = Table.All.ToArray(), Items = ItemNames?.Invoke() });
                    lastState = null; // resend paused state to the new client
                    Connected = true;
                    break;
                case "disconnected":
                    Connected = false;
                    Table.AllOff();
                    SwitchOffApplied();
                    pendingNumbers.Clear();
                    foreach (var c in cheats) if (c.Info.Kind != CheatKind.Toggle) Off(c); // continuous numbers and stateful actions back to normal
                    break;
                case "hotkeys":
                    hotkeys = m.Hotkeys ?? new Dictionary<string, string>();
                    break;
                case "set":
                    Set(m.CheatId ?? "", m.Value);
                    break;
                case "action":
                    if (m.CheatId == null || !Table.TryGet(m.CheatId, out var a) || a.Broken || (a.Kind != CheatKind.Action && a.Kind != CheatKind.List))
                        Error(m.CheatId, "unknown or broken action");
                    else if (state != GuardState.Running)
                        Error(m.CheatId, NotRunningHint);
                    else
                    {
                        Run(byId[m.CheatId], m.Value, m.Text, m.Key);
                        ReportGameValues(); // actions change numbers the app shows (attributes, points)
                    }
                    break;
                case "list":
                    if (m.CheatId != null && byId.TryGetValue(m.CheatId, out var lc) && lc is IListSource src)
                        send(new Message { Type = "list", CheatId = m.CheatId, Items = state == GuardState.Running ? Entries(lc, src, m.Key) : new string[0] });
                    break;
                default:
                    if (Extra == null) break;
                    try { var reply = Extra(m); if (reply != null) send(reply); }
                    catch (Exception e) { Error(null, m.Type + ": " + e.Message); }
                    break;
            }
        }

        void Set(string id, double value)
        {
            if (!Table.Set(id, value)) { Error(id, "unknown or broken cheat"); return; }
            var info = Table.Get(id);
            if (info.Kind == CheatKind.Number) pendingNumbers.Add(id);
            if (info.Kind == CheatKind.Toggle && info.Value == 0 && applied.Remove(id)) Off(byId[id]);
            send(new Message { Type = "state", Cheats = Table.All.ToArray() });
        }

        // On entering a world (or a new client connecting in one): show the character's own values,
        // so pressing Set unchanged can't lower a saved max health. Only reads, never writes.
        void ReportGameValues()
        {
            foreach (var c in cheats)
            {
                if (c.Info.Broken || (c.Info.Kind == CheatKind.Toggle && c.Info.Value != 0)) continue;
                double? v;
                try { v = c.Read(); }
                catch (Exception e) { Break(c, e); continue; }
                if (v is double d) Table.Set(c.Info.Id, d);
            }
            send(new Message { Type = "state", Cheats = Table.All.ToArray() });
        }

        void SwitchOffApplied()
        {
            var ids = applied.ToList(); // Off can break a row, which removes it from applied
            applied.Clear();
            foreach (var id in ids) Off(byId[id]);
        }

        void PollHotkeys(GuardState state)
        {
            foreach (var kv in hotkeys)
            {
                bool down = game.Foreground && game.KeyDown(kv.Value);
                if (!down) { keysHeld.Remove(kv.Key); continue; }
                if (!keysHeld.Add(kv.Key)) continue; // still held
                if (!Table.TryGet(kv.Key, out var info)) continue; // hotkey for a cheat this module doesn't have
                if (info.Kind == CheatKind.Toggle) Set(kv.Key, info.Value == 0 ? 1 : 0);
                else if (info.Kind == CheatKind.Action && state == GuardState.Running && !info.Broken) Run(byId[kv.Key], 0, null);
            }
        }

        // A cheat that throws while running is marked broken instead of taking the game down.
        string[] Entries(ICheat c, IListSource src, string? parentKey)
        {
            try { return src.Entries(parentKey); }
            catch (Exception e) { Error(c.Info.Id, e.Message); return new string[0]; }
        }

        void Run(ICheat c, double value, string? args, string? key = null)
        {
            try
            {
                var done = c.Apply(value, args, key);
                if (done != null) send(new Message { Type = "done", CheatId = c.Info.Id, Text = done });
            }
            // Bad input or the wrong moment (Blood Moon at noon, no boss picked): report it, the action stays usable.
            catch (Exception e) when ((c.Info.Kind == CheatKind.Action || c.Info.Kind == CheatKind.List) && (e is ArgumentException || e is FormatException || e is InvalidOperationException))
            { Error(c.Info.Id, e.Message); }
            catch (Exception e) { Break(c, e); }
        }

        void Off(ICheat c)
        {
            try { c.Off(); }
            catch (Exception e) { Break(c, e); }
        }

        void Break(ICheat c, Exception e)
        {
            Table.MarkBroken(c.Info.Id, e.GetType().Name + ": " + e.Message);
            applied.Remove(c.Info.Id);
            Error(c.Info.Id, e.Message);
            send(new Message { Type = "state", Cheats = Table.All.ToArray() });
        }

        void Error(string? id, string text) => send(new Message { Type = "error", CheatId = id, Text = text });
    }

    public static class ModuleStart
    {
        static readonly object Gate = new object();
        static bool started;

        // 0 = started now, 1 = already running in this process (reconnects reuse it).
        public static int Run(Func<Host> build)
        {
            lock (Gate)
            {
                if (started) return 1;
                build();
                started = true;
                return 0;
            }
        }
    }
}
