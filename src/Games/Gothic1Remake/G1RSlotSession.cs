using System.Globalization;
using System.IO;
using System.Text;
using Trainer.Core;

namespace TrainerApp;

// Gothic 1 Remake allows no injected code, so the app drives the G1R Cheat Menu mod (2.8.0+, CMBridge.as) through two
// save slots: it rewrites Kandro78-G1RCheatMenu-AppIn.sav with a numbered command, the mod runs it on its own menu pages
// and answers in -AppOut.sav (both UCMBridgeSlot: one TArray<FString> Lines). Rows are the menu's own entries, read at
// the start: small pages give one row per entry, long pages one list row. This class stands in for an in-game module.
public sealed class G1RSlotSession : IDisposable
{
    public const string InName = "Kandro78-G1RCheatMenu-AppIn.sav", OutName = "Kandro78-G1RCheatMenu-AppOut.sav";
    public const string NoBridge = "The G1R Cheat Menu didn't answer. It needs version 2.8.0 or newer, enabled in the game's Mods menu, and a loaded save.";
    const string ClassPath = "/Script/Angelscript.CMBridgeSlot";
    const int ListAbove = 12; // pages with more entries become one list row

    public static string DefaultDir => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "G1R", "Saved", "SaveGames");

    // The Cheat Menu is ticked in the game's mod list (the game keeps the ticks in Saved\Mods.ini).
    public static bool ModEnabled(string? savedDir = null)
    {
        var ini = Path.Combine(savedDir ?? Path.GetDirectoryName(DefaultDir)!, "Mods.ini");
        return File.Exists(ini) && File.ReadLines(ini).Any(l => l.Trim().Equals("Kandro78-G1RCheatMenu=1", StringComparison.OrdinalIgnoreCase));
    }

    public event Action<Message>? Received;
    public event Action? Disconnected;

    readonly string dir;
    readonly int answerMs;
    readonly object gate = new();
    readonly byte[] header;
    Task tail = Task.CompletedTask;
    List<string> first = new(); // the catalog read while connecting
    long seq = DateTime.UtcNow.Ticks / 10_000; // never repeats a number an earlier run left in the slot
    bool closed; // Dispose ran
    bool lost; // a command got no answer: later ones are dropped, but Dispose still switches off and removes the slots
    // Toggles the app switched on, switched off again when it leaves.
    readonly HashSet<string> switchedOn = new();
    readonly Dictionary<string, CheatInfo> rows = new();

    G1RSlotSession(string dir, byte[] header, int answerMs) { this.dir = dir; this.header = header; this.answerMs = answerMs; }

    // Waits until the mod answers with a loaded save (it looks for the slot every 2 s while idle).
    public static async Task<G1RSlotSession> ConnectAsync(string? dir = null, int waitMs = 120000, int answerMs = 5000)
    {
        dir ??= DefaultDir;
        var s = new G1RSlotSession(dir, Header(dir), answerMs);
        var until = DateTime.UtcNow.AddMilliseconds(waitMs);
        while (true)
        {
            var (status, data) = await Task.Run(() => s.Ask("pages", 3000));
            if (status == "ok") { s.first = data; return s; }
            if (DateTime.UtcNow > until)
            {
                s.Dispose();
                throw new InvalidOperationException(status == "nohero" ? "Load a save in Gothic 1 Remake first." : NoBridge);
            }
            await Task.Delay(1000);
        }
    }

    public void Start()
    {
        var cheats = Rows(first);
        foreach (var c in cheats) rows[c.Id] = c;
        Received?.Invoke(new Message { Type = "hello", Game = "Gothic 1 Remake", Version = "Cheat Menu bridge", Cheats = cheats });
        Received?.Invoke(new Message { Type = "paused", Text = "Running" });
    }

    // P lines name pages, E lines are entries: E path index kind id label value.
    internal static CheatInfo[] Rows(IEnumerable<string> data)
    {
        var titles = new Dictionary<string, string>();
        var pages = new List<(string path, List<string[]> entries)>();
        foreach (var line in data)
        {
            var f = line.Split('\t');
            if (f[0] == "P" && f.Length >= 3) { titles[f[1]] = f[2]; pages.Add((f[1], new())); }
            else if (f[0] == "E" && f.Length >= 7 && f[3] != "page" && pages.Count > 0 && pages[^1].path == f[1]) pages[^1].entries.Add(f);
        }
        var result = new List<CheatInfo>();
        foreach (var (path, entries) in pages)
        {
            if (entries.Count == 0) continue;
            var group = string.Join(" / ", Prefixes(path).Select(p => titles.GetValueOrDefault(p, p)));
            // Toggles always get their own row (a list can't show their state); long runs of the rest become one list.
            var rest = entries.Where(e => e[3] != "toggle").ToList();
            var own = rest.Count > ListAbove ? entries.Except(rest).ToList() : entries;
            foreach (var e in own)
            {
                var c = new CheatInfo { Id = $"g1r|{path}|{e[2]}|{e[4]}", Name = e[5], Group = group };
                switch (e[3])
                {
                    case "toggle": c.Kind = CheatKind.Toggle; c.Value = IsOn(e[6]) ? 1 : 0; break;
                    case "value": c.Kind = CheatKind.Action; c.Verbs = new[] { "−", "+" }; c.Tip = "Now: " + e[6]; break;
                    default: c.Kind = CheatKind.Action; break;
                }
                result.Add(c);
            }
            if (own != entries)
                result.Add(new CheatInfo { Id = "g1r|list|" + path, Name = titles[path], Group = group, Kind = CheatKind.List,
                    Verbs = rest.Any(e => e[3] == "value") ? new[] { "Use", "−", "+" } : new[] { "Use" } });
        }
        return result.ToArray();
    }

    // "4.2.1" -> "4", "4.2", "4.2.1"
    static IEnumerable<string> Prefixes(string path)
    {
        var parts = path.Split('.');
        for (int i = 1; i <= parts.Length; i++) yield return string.Join(".", parts.Take(i));
    }

    // The bridge sends a toggle's state as 1 or 0, not the menu's translated ON/OFF.
    static bool IsOn(string value) => value == "1";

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
                var p = id.Split('|');
                switch (m.Type)
                {
                    case "set" when p.Length == 4:
                        Run($"set {p[1]} {p[2]} {p[3]} {(m.Value != 0 ? 1 : 0)}", id, p[1]);
                        if (m.Value != 0) switchedOn.Add(id); else switchedOn.Remove(id);
                        break;
                    case "action" when p.Length == 4:
                        int dir = rows.TryGetValue(id, out var c) && c.Verbs != null ? (m.Value == 0 ? -1 : 1) : 0;
                        Run($"run {p[1]} {p[2]} {p[3]} {dir}", id, p[1]);
                        break;
                    case "action" when p.Length == 3 && p[1] == "list":
                        var k = (m.Key ?? "").Split('|');
                        if (k.Length != 2) throw new ArgumentException("pick an entry first");
                        Run($"run {p[2]} {k[0]} {k[1]} {(int)m.Value switch { 1 => -1, 2 => 1, _ => 0 }}", id, p[2]);
                        SendList(id, p[2]);
                        break;
                    case "list" when p.Length == 3 && p[1] == "list":
                        SendList(id, p[2]);
                        break;
                    default: throw new ArgumentException("unknown cheat");
                }
            }
        }
        catch (ArgumentException e) { Reply(new Message { Type = "error", CheatId = m.CheatId, Text = e.Message }); }
        catch (IOException) { Lost(); }
    }

    // Runs one command; the answer's first line is the menu's own status text, then the page's entries.
    void Run(string command, string id, string path)
    {
        var (status, data) = Ask(command);
        if (status == "changed") throw new ArgumentException("the menu page changed; reconnect to reload the rows");
        if (status == "nohero") throw new ArgumentException("no save loaded");
        if (status != "ok") throw new ArgumentException("the menu refused: " + status);
        var states = new List<CheatInfo>();
        string? now = null;
        foreach (var line in data.Skip(1))
        {
            var f = line.Split('\t');
            if (f.Length < 7 || f[1] != path) continue;
            var rid = $"g1r|{f[1]}|{f[2]}|{f[4]}";
            if (f[3] == "toggle" && rows.ContainsKey(rid)) states.Add(new CheatInfo { Id = rid, Kind = CheatKind.Toggle, Value = IsOn(f[6]) ? 1 : 0 });
            if (rid == id && f[3] == "value") now = f[6];
        }
        if (states.Count > 0) Reply(new Message { Type = "state", Cheats = states.ToArray() });
        var text = data.Count > 0 && data[0].Trim().Length > 0 ? data[0].Trim() : "Done.";
        if (now != null) text += " (now " + now + ")";
        Reply(new Message { Type = "done", CheatId = id, Text = text });
    }

    void SendList(string id, string path)
    {
        var (status, data) = Ask("page " + path);
        if (status != "ok") throw new ArgumentException(status == "nohero" ? "no save loaded" : "the menu refused: " + status);
        var items = data.Select(l => l.Split('\t')).Where(f => f.Length >= 7 && f[3] is not ("page" or "toggle"))
            .Select(f => $"{f[2]}|{f[4]}\t{f[5]}{(f[6].Length > 0 ? "  " + f[6] : "")}").ToArray();
        Reply(new Message { Type = "list", CheatId = id, Items = items });
    }

    // Leaving: switch off what the app switched on, then remove both slots so the mod goes back to idling.
    public void Dispose()
    {
        lock (gate)
        {
            if (closed) return;
            foreach (var id in switchedOn)
            {
                var p = id.Split('|');
                try { if (Ask($"set {p[1]} {p[2]} {p[3]} 0", 2000).status == "") break; } catch (IOException) { break; }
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

    // ---- the slots ----

    // Writes the command, then reads AppOut until it carries the same number. A timeout means the game is gone or its
    // timers are paused (loading screen, the "press a key" screen after a load).
    (string status, List<string> data) Ask(string command, int ms = 0)
    {
        var n = (++seq).ToString(CultureInfo.InvariantCulture);
        // In place, one write: a sandboxed test runner only reaches the real file by overwriting, and the mod
        // reads a half-written file as no slot and tries again.
        var slot = Slot(header, new[] { n, command });
        for (int tries = 1; ; tries++) // the mod may be reading it right now (sharing violation)
        {
            try { File.WriteAllBytes(Path.Combine(dir, InName), slot); break; }
            catch (IOException) when (tries < 10) { Thread.Sleep(50); }
        }
        var until = DateTime.UtcNow.AddMilliseconds(ms > 0 ? ms : answerMs);
        while (DateTime.UtcNow < until)
        {
            Thread.Sleep(100);
            List<string>? lines;
            try { lines = Read(File.ReadAllBytes(Path.Combine(dir, OutName))); }
            catch (IOException) { continue; } // missing or being written
            if (lines is { Count: >= 2 } && lines[0] == n) return (lines[1], lines.Skip(2).ToList());
        }
        if (ms > 0) return ("", new());
        throw new IOException("no answer");
    }

    // The engine part of a slot header (GVAS magic, versions, custom versions) up to the class name, taken from a slot the
    // game wrote; the Cheat Menu writes several. shortcut: assumes the first "/Script/" string is the class name.
    internal static byte[] Header(string dir)
    {
        var files = new[] { OutName, "Kandro78-G1RCheatMenu-Keys.sav", "Kandro78-G1RCheatMenu-Positions.sav" }.Select(f => Path.Combine(dir, f))
            .Concat(Directory.Exists(dir) ? Directory.GetFiles(dir, "Kandro78-*.sav") : Array.Empty<string>()).Where(File.Exists);
        foreach (var f in files)
        {
            var b = File.ReadAllBytes(f);
            if (b.Length < 8 || Encoding.ASCII.GetString(b, 0, 4) != "GVAS") continue;
            int i = IndexOf(b, Encoding.ASCII.GetBytes("/Script/"), 0);
            if (i >= 4 && BitConverter.ToInt32(b, i - 4) is > 8 and < 200) return b[..(i - 4)];
        }
        throw new InvalidOperationException("No G1R Cheat Menu save slot found. Start the game once with the Cheat Menu enabled.");
    }

    internal static byte[] Slot(byte[] header, IList<string> lines)
    {
        var ms = new MemoryStream();
        var w = new BinaryWriter(ms);
        w.Write(header);
        Str(w, ClassPath);
        w.Write((byte)0);
        Str(w, "Lines"); Str(w, "ArrayProperty"); w.Write(1); Str(w, "StrProperty"); w.Write(0);
        var body = new MemoryStream();
        var bw = new BinaryWriter(body);
        bw.Write(lines.Count);
        foreach (var l in lines) Str(bw, l);
        w.Write((int)body.Length);
        w.Write((byte)0);
        w.Write(body.ToArray());
        Str(w, "None");
        w.Write(0);
        return ms.ToArray();
    }

    // UE FString: ASCII as a positive length with the 0, anything else UTF-16 with a negative length.
    static void Str(BinaryWriter w, string s)
    {
        if (s.All(ch => ch < 128))
        {
            w.Write(s.Length + 1);
            w.Write(Encoding.ASCII.GetBytes(s));
            w.Write((byte)0);
        }
        else
        {
            w.Write(-(s.Length + 1));
            w.Write(Encoding.Unicode.GetBytes(s));
            w.Write((short)0);
        }
    }

    // The Lines array of a UCMBridgeSlot; null when the file doesn't parse (half written, another class).
    internal static List<string>? Read(byte[] b)
    {
        int i = IndexOf(b, Encoding.ASCII.GetBytes("StrProperty\0"), 0);
        if (i < 0) return null;
        int p = i + 12 + 4 + 4 + 1; // params count, size, flags
        try
        {
            int count = BitConverter.ToInt32(b, p);
            p += 4;
            if (count < 0 || count > 100_000) return null;
            var lines = new List<string>(count);
            for (int k = 0; k < count; k++)
            {
                int len = BitConverter.ToInt32(b, p);
                p += 4;
                if (len == 0) { lines.Add(""); continue; }
                if (len > 0) { lines.Add(Encoding.Latin1.GetString(b, p, len - 1)); p += len; }
                else { lines.Add(Encoding.Unicode.GetString(b, p, (-len - 1) * 2)); p += -len * 2; }
                if (p > b.Length) return null;
            }
            return lines;
        }
        catch (ArgumentException) { return null; }
    }

    static int IndexOf(byte[] b, byte[] what, int from)
    {
        for (int i = from; i <= b.Length - what.Length; i++)
        {
            int k = 0;
            while (k < what.Length && b[i + k] == what[k]) k++;
            if (k == what.Length) return i;
        }
        return -1;
    }
}
