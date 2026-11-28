using System.Globalization;
using System.IO;
using System.Text;
using Trainer.Core;

namespace TrainerApp;

// Oblivion Remastered needs no injected module: its Cheat Menu (UE4SS Lua, 1.1.0+) polls hub-in.txt in its own mod folder
// from the game's tick, runs the numbered command on the menu's own rows and answers in hub-out.txt (the number, a status,
// the menu's message, data lines, END). Rows are the menu's rows at connect, ids "<tab>/<label>" in English.
public sealed class ORFileSession : IDisposable
{
    public const string InName = "hub-in.txt", OutName = "hub-out.txt";
    public const string NoBridge = "The Oblivion Remastered Cheat Menu didn't answer. It needs version 1.1.0 or newer with UE4SS and ConsoleUtils, and a loaded save.";
    public const string NoMod = "The Oblivion Remastered Cheat Menu isn't installed (ue4ss\\Mods\\ORCheatMenu next to the game's exe).";

    // The mod's folder, from the running game's exe: <game>\OblivionRemastered\Binaries\Win64\ue4ss\Mods\ORCheatMenu
    public static string ModDir(string exeDir) => Path.Combine(exeDir, "ue4ss", "Mods", "ORCheatMenu");

    public event Action<Message>? Received;
    public event Action? Disconnected;

    readonly string dir;
    readonly int answerMs;
    readonly object gate = new();
    Task tail = Task.CompletedTask;
    List<string> first = new();
    long seq = DateTime.UtcNow.Ticks / 10_000; // never repeats a number an earlier run left in the file
    bool closed, lost;
    readonly Dictionary<string, CheatInfo> rows = new();
    readonly Dictionary<string, string> kinds = new(); // id -> the mod's row kind
    readonly HashSet<string> switched = new(); // toggles on and multipliers off Normal that the app set: undone on leaving

    ORFileSession(string dir, int answerMs) { this.dir = dir; this.answerMs = answerMs; }

    public static async Task<ORFileSession> ConnectAsync(string dir, int waitMs = 120000, int answerMs = 5000)
    {
        if (!Directory.Exists(dir)) throw new InvalidOperationException(NoMod);
        var s = new ORFileSession(dir, answerMs);
        var until = DateTime.UtcNow.AddMilliseconds(waitMs);
        while (true)
        {
            var (status, _, data) = await Task.Run(() => s.Ask("rows", 3000));
            if (status == "ok") { s.first = data; return s; }
            if (DateTime.UtcNow > until)
            {
                s.Dispose();
                throw new InvalidOperationException(status == "noload" ? "Load a save in Oblivion Remastered first." : NoBridge);
            }
            await Task.Delay(1000);
        }
    }

    public void Start()
    {
        var cheats = Rows(first, kinds);
        foreach (var c in cheats) rows[c.Id] = c;
        Received?.Invoke(new Message { Type = "hello", Game = "Oblivion Remastered", Version = "Cheat Menu bridge", Cheats = cheats });
        Received?.Invoke(new Message { Type = "paused", Text = "Running" });
    }

    static double Num(string s) => double.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out var v) ? v : 0;

    // R id tab kind label value min max options verbs desc
    internal static CheatInfo[] Rows(IEnumerable<string> data, Dictionary<string, string>? kinds = null)
    {
        var result = new List<CheatInfo>();
        foreach (var line in data)
        {
            var f = line.Split('\t');
            if (f[0] != "R" || f.Length < 11) continue;
            var c = new CheatInfo { Id = f[1], Group = f[2], Name = f[4], Tip = f[10].Length > 0 ? f[10] : null };
            var opts = f[8].Length > 0 ? f[8].Split('|') : null;
            switch (f[3])
            {
                case "toggle": c.Kind = CheatKind.Toggle; c.Value = Num(f[5]) != 0 ? 1 : 0; break;
                case "number": c.Kind = CheatKind.Number; c.Value = Num(f[5]); c.Min = Num(f[6]); c.Max = Num(f[7]); break;
                // a pick list: "Label=index"; Normal (index 1) is the safe reset of the multipliers
                case "choice":
                    c.Kind = CheatKind.Number; c.Options = opts; c.Value = Num(f[5]); c.Min = 1; c.Max = opts?.Length ?? 1;
                    if (opts?[0].StartsWith("Normal=") == true) c.Default = 1;
                    break;
                case "amount": c.Kind = CheatKind.Action; c.Options = opts; break; // "1,000=1000": the action's argument
                case "link": c.Kind = CheatKind.List; c.Verbs = f[9].Length > 0 ? f[9].Split('|') : null; break;
                case "info": c.Kind = CheatKind.Info; c.Tip = f[5]; break;
                default: c.Kind = CheatKind.Action; break;
            }
            if (kinds != null) kinds[c.Id] = f[3];
            result.Add(c);
        }
        return result.ToArray();
    }

    public void Send(Message m)
    {
        lock (gate) tail = tail.ContinueWith(_ => Handle(m), TaskScheduler.Default);
    }

    void Handle(Message m)
    {
        try
        {
            lock (gate)
            {
                if (closed || lost) return;
                var id = m.CheatId ?? "";
                if (!rows.TryGetValue(id, out var c)) throw new ArgumentException("unknown cheat");
                var kind = kinds.GetValueOrDefault(id, "");
                switch (m.Type)
                {
                    case "set" when c.Kind is CheatKind.Toggle or CheatKind.Number:
                        var v = c.Kind == CheatKind.Toggle ? (m.Value != 0 ? 1 : 0) : m.Value;
                        Run($"set\t{id}\t{v.ToString(CultureInfo.InvariantCulture)}", id);
                        bool off = c.Kind == CheatKind.Toggle ? v == 0 : (c.Default == null || v == c.Default);
                        if (c.Kind == CheatKind.Toggle || c.Default != null) { if (off) switched.Remove(id); else switched.Add(id); }
                        break;
                    case "action" when c.Kind == CheatKind.List:
                        if (string.IsNullOrEmpty(m.Key)) throw new ArgumentException("pick an entry first");
                        Run($"pick\t{id}\t{m.Key}\t{(int)m.Value}", id);
                        break;
                    case "action" when kind == "amount":
                        Run($"run\t{id}\t{m.Text}", id);
                        break;
                    case "action":
                        Run($"run\t{id}", id);
                        break;
                    case "list" when c.Kind == CheatKind.List:
                        var (status, msg, data) = Ask($"list\t{id}");
                        Check(status, msg);
                        Reply(new Message { Type = "list", CheatId = id, Items = data.Where(l => l.StartsWith("I\t")).Select(l => l[2..]).ToArray() });
                        break;
                    default: throw new ArgumentException("not supported");
                }
            }
        }
        catch (ArgumentException e) { Reply(new Message { Type = "error", CheatId = m.CheatId, Text = e.Message }); }
        catch (IOException) { Lost(); }
    }

    static void Check(string status, string msg)
    {
        if (status == "noload") throw new ArgumentException("load a save first");
        if (status != "ok") throw new ArgumentException(msg.Length > 0 ? msg : "the menu refused: " + status);
    }

    // One command; V lines carry the tab's switches and the row's new value after it.
    void Run(string command, string id)
    {
        var (status, msg, data) = Ask(command);
        Check(status, msg);
        var states = new List<CheatInfo>();
        foreach (var line in data)
        {
            var f = line.Split('\t');
            if (f.Length < 3 || f[0] != "V" || !rows.TryGetValue(f[1], out var c)) continue;
            if (c.Kind == CheatKind.Toggle) states.Add(new CheatInfo { Id = c.Id, Kind = c.Kind, Value = Num(f[2]) != 0 ? 1 : 0 });
            else if (c.Kind == CheatKind.Number) states.Add(new CheatInfo { Id = c.Id, Kind = c.Kind, Value = Num(f[2]) });
        }
        if (states.Count > 0) Reply(new Message { Type = "state", Cheats = states.ToArray() });
        Reply(new Message { Type = "done", CheatId = id, Text = msg.Length > 0 ? msg : "Done." });
    }

    // Leaving: switch off what the app switched on, then remove both files so the mod has nothing to answer.
    public void Dispose()
    {
        lock (gate)
        {
            if (closed) return;
            foreach (var id in switched)
            {
                var c = rows[id];
                var back = c.Kind == CheatKind.Toggle ? 0 : c.Default ?? 1;
                try { if (Ask($"set\t{id}\t{back.ToString(CultureInfo.InvariantCulture)}", 2000).status == "") break; } catch (IOException) { break; }
            }
            closed = true;
            foreach (var n in new[] { InName, OutName })
                try { File.Delete(Path.Combine(dir, n)); } catch (IOException) { } catch (UnauthorizedAccessException) { }
        }
    }

    void Lost()
    {
        lock (gate) { if (closed || lost) return; lost = true; }
        Disconnected?.Invoke();
    }

    void Reply(Message m) => Received?.Invoke(m);

    // Writes "<n>\n<command>\n", then reads hub-out.txt until it starts with the same number and ends with END. A timeout
    // means the game is gone or not ticking (loading screen, the start screen).
    (string status, string msg, List<string> data) Ask(string command, int ms = 0)
    {
        var n = (++seq).ToString(CultureInfo.InvariantCulture);
        var bytes = new UTF8Encoding(false).GetBytes(n + "\n" + command + "\n");
        for (int tries = 1; ; tries++) // the mod may be reading it right now (sharing violation)
        {
            // In place, one write: a sandboxed test runner only reaches the real file by overwriting.
            try { File.WriteAllBytes(Path.Combine(dir, InName), bytes); break; }
            catch (IOException) when (tries < 10) { Thread.Sleep(50); }
        }
        var until = DateTime.UtcNow.AddMilliseconds(ms > 0 ? ms : answerMs);
        while (DateTime.UtcNow < until)
        {
            Thread.Sleep(100);
            string text;
            // shares write access: the mod's write must never fail because this read holds the file
            try
            {
                using var fs = new FileStream(Path.Combine(dir, OutName), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var sr = new StreamReader(fs, Encoding.UTF8);
                text = sr.ReadToEnd();
            }
            catch (IOException) { continue; } // missing or being written
            var lines = text.Replace("\r", "").Split('\n').ToList();
            if (lines.Count > 0 && lines[^1] == "") lines.RemoveAt(lines.Count - 1);
            if (lines.Count >= 4 && lines[0] == n && lines[^1] == "END") return (lines[1], lines[2], lines.Skip(3).Take(lines.Count - 4).ToList());
        }
        if (ms > 0) return ("", "", new());
        throw new IOException("no answer");
    }
}
