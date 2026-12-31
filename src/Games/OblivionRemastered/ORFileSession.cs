using System.Globalization;
using System.IO;
using System.Text;
using Trainer.Core;

namespace TrainerApp;

// Oblivion Remastered and Lords of the Fallen need no injected module: their Cheat Menus (UE4SS Lua; OR 1.1.0+, LotF 0.2.0+)
// poll hub-in.txt in their own mod folder from the game's tick, run the numbered command on the menu's own rows and answer
// in hub-out.txt (the number, a status, the menu's message, data lines, END). Rows are the menu's rows at connect, ids
// "<tab>/<label>" in English. An optional 12th row field is the default option (LotF's x1), put back on leaving.
public class ORFileSession : PolledSession
{
    public const string InName = "hub-in.txt", OutName = "hub-out.txt";
    public const string NoBridge = "The Oblivion Remastered Cheat Menu didn't answer. It needs version 1.1.0 or newer with UE4SS and ConsoleUtils, and a loaded save.";
    public const string NoMod = "The Oblivion Remastered Cheat Menu isn't installed (ue4ss\\Mods\\ORCheatMenu next to the game's exe).";

    public const string LotFGame = "Lords of the Fallen", LotFFolder = "LOTFCheatMenu";
    public const string LotFNoBridge = "The Lords of the Fallen Cheat Menu didn't answer. It needs version 0.2.0 or newer with UE4SS, and the game started without Easy Anti-Cheat.";
    public const string LotFNoMod = "The Lords of the Fallen Cheat Menu 0.2.0 or newer with UE4SS is needed (ue4ss\\Mods\\LOTFCheatMenu next to the game's exe, enabled in mods.txt).";

    public static string Folder(string game) => game == LotFGame ? LotFFolder : "ORCheatMenu";
    public static string ModDir(string exeDir, string folder = "ORCheatMenu") => Path.Combine(exeDir, "ue4ss", "Mods", folder);

    // True when UE4SS and the mod folder are installed and enabled beside the game's shipping exe.
    public static bool ModEnabled(string exeDir, bool ue4ssLoaded = false, string folder = "ORCheatMenu")
    {
        var modDir = ModDir(exeDir, folder);
        if (!File.Exists(Path.Combine(modDir, "Scripts", "main.lua"))) return false;
        if (!ue4ssLoaded && !File.Exists(Path.Combine(exeDir, "dwmapi.dll")) && !File.Exists(Path.Combine(exeDir, "xinput1_3.dll"))) return false;
        if (File.Exists(Path.Combine(modDir, "enabled.txt"))) return true;
        var modsTxt = Path.Combine(exeDir, "ue4ss", "Mods", "mods.txt");
        return File.Exists(modsTxt) && File.ReadLines(modsTxt).Any(l =>
        {
            var s = l.Split(';')[0].Trim();
            var c = s.IndexOf(':');
            return c > 0 && s[..c].Trim().Equals(folder, StringComparison.OrdinalIgnoreCase) && s[(c + 1)..].Trim() == "1";
        });
    }

    List<string> first = new();
    protected readonly Dictionary<string, string> kinds = new(); // id -> the mod's row kind
    protected readonly HashSet<string> switched = new(); // toggles on and multipliers off Normal that the app set: undone on leaving

    readonly string game;
    protected ORFileSession(string dir, int answerMs, int pid, string game) : base(dir, answerMs, pid) { this.game = game; }

    public static async Task<ORFileSession> ConnectAsync(string dir, int waitMs = 120000, int answerMs = 5000, int pid = 0, string game = "Oblivion Remastered")
    {
        var lotf = game == LotFGame;
        if (!Directory.Exists(dir)) throw new InvalidOperationException(lotf ? LotFNoMod : NoMod);
        var s = new ORFileSession(dir, answerMs, pid, game);
        var until = DateTime.UtcNow.AddMilliseconds(waitMs);
        while (true)
        {
            var (status, _, data) = await Task.Run(() => s.Ask("rows", 3000));
            if (status == "ok") { s.first = data; return s; }
            if (DateTime.UtcNow > until)
            {
                s.Dispose();
                throw new InvalidOperationException(status == "noload" ? $"Load a save in {game} first." : lotf ? LotFNoBridge : NoBridge);
            }
            await Task.Delay(1000);
        }
    }

    public virtual void Start() => StartSession(game, Rows(first, kinds));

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
                case "choice":
                    c.Kind = CheatKind.Number; c.Options = opts; c.Value = Num(f[5]); c.Min = 1; c.Max = opts?.Length ?? 1;
                    if (opts?[0].StartsWith("Normal=") == true) c.Default = 1;
                    if (f.Length > 11 && f[11].Length > 0) c.Default = Num(f[11]);
                    break;
                case "amount": c.Kind = CheatKind.Action; c.Options = opts; break;
                case "link": c.Kind = CheatKind.List; c.Verbs = f[9].Length > 0 ? f[9].Split('|') : null; break;
                case "info": c.Kind = CheatKind.Info; c.Tip = f[5]; break;
                case "status": c.Kind = CheatKind.Info; break; // its lines come with every answer (BG3)
                default: c.Kind = CheatKind.Action; c.Verbs = f[9].Length > 0 ? f[9].Split('|') : null; break;
            }
            if (kinds != null) kinds[c.Id] = f[3];
            result.Add(c);
        }
        return result.ToArray();
    }

    protected override void Handle(Message m)
    {
        var id = m.CheatId ?? "";
        if (!rows.TryGetValue(id, out var c)) throw new ArgumentException("unknown cheat");
        var kind = kinds.GetValueOrDefault(id, "");
        switch (m.Type)
        {
            case "set" when c.Kind is CheatKind.Toggle or CheatKind.Number:
                var v = c.Kind == CheatKind.Toggle ? (m.Value != 0 ? 1 : 0) : m.Value;
                Run($"set\t{id}\t{v.ToString(CultureInfo.InvariantCulture)}", id);
                bool off = c.Kind == CheatKind.Toggle ? v == 0 : (c.Default == null || v == c.Default);
                if (c.Kind == CheatKind.Toggle || c.Default != null) { if (off) switched.Remove(SwitchKey(id)); else switched.Add(SwitchKey(id)); }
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

    protected virtual string SwitchKey(string id) => id;

    protected static void Check(string status, string msg)
    {
        if (status == "noload") throw new ArgumentException("load a save first");
        if (status != "ok") throw new ArgumentException(msg.Length > 0 ? msg : "the menu refused: " + status);
    }

    void Run(string command, string id)
    {
        var (status, msg, data) = Ask(command);
        Check(status, msg);
        var states = States(data);
        if (states.Count > 0) Reply(new Message { Type = "state", Cheats = states.ToArray() });
        Reply(new Message { Type = "done", CheatId = id, Text = msg.Length > 0 ? msg : "Done." });
    }

    protected List<CheatInfo> States(List<string> data)
    {
        var states = new List<CheatInfo>();
        foreach (var line in data)
        {
            var f = line.Split('\t');
            if (f.Length < 3 || f[0] != "V" || !rows.TryGetValue(f[1], out var c)) continue;
            if (c.Kind == CheatKind.Toggle) states.Add(new CheatInfo { Id = c.Id, Kind = c.Kind, Value = Num(f[2]) != 0 ? 1 : 0 });
            else if (c.Kind == CheatKind.Number) states.Add(new CheatInfo { Id = c.Id, Kind = c.Kind, Value = Num(f[2]), Options = c.Options });
        }
        return states;
    }

    public override void Dispose()
    {
        lock (gate)
        {
            if (closed) return;
            foreach (var command in LeaveCommands())
                try { if (Ask(command, 2000).status == "") break; } catch (IOException) { break; }
            FinishDispose(InName, OutName);
        }
    }

    protected virtual IEnumerable<string> LeaveCommands() => switched.Select(id =>
        $"set\t{id}\t{(rows[id].Kind == CheatKind.Toggle ? 0 : rows[id].Default ?? 1).ToString(CultureInfo.InvariantCulture)}");

    protected virtual (string status, string msg, List<string> data) Ask(string command, int ms = 0)
    {
        var n = (++seq).ToString(CultureInfo.InvariantCulture);
        WriteSlot(InName, new UTF8Encoding(false).GetBytes(n + "\n" + command + "\n"));
        var until = DateTime.UtcNow.AddMilliseconds(ms > 0 ? ms : answerMs);
        while (DateTime.UtcNow < until)
        {
            Thread.Sleep(100);
            string text;
            try
            {
                using var fs = new FileStream(Path.Combine(dir, OutName), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var sr = new StreamReader(fs, Encoding.UTF8);
                text = sr.ReadToEnd();
            }
            catch (IOException) { continue; }
            var lines = text.Replace("\r", "").Split('\n').ToList();
            if (lines.Count > 0 && lines[^1] == "") lines.RemoveAt(lines.Count - 1);
            if (lines.Count >= 4 && lines[0] == n && lines[^1] == "END") return (lines[1], lines[2], lines.Skip(3).Take(lines.Count - 4).ToList());
        }
        if (ms > 0) return ("", "", new());
        throw new IOException("no answer");
    }
}
