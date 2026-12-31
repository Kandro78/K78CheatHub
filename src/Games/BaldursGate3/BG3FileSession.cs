using System.IO;
using Trainer.Core;

namespace TrainerApp;

// Baldur's Gate 3: the Oblivion Remastered file route on the BG3 Cheat Menu (Script Extender Lua, 1.1.0+, Client\Hub.lua).
// The files are in the Script Extender's folder, the only place its Lua may write to. Differences to the other two games:
// rows come before a save is loaded (the hub connects at the main menu), every load restarts the mod's Lua, so silence
// means loading and not a lost game, and most cheats belong to the character selected in the game.
public sealed class BG3FileSession : ORFileSession
{
    public const string BG3Game = "Baldurs Gate 3"; // the game folder's name; the title has the apostrophe
    const string InfoId = "who", ModUuid = "7d0f6c52-3f0e-4c0b-9a55-6b1f4f8e7b78";
    public const string BG3NoMod = "The Baldur's Gate 3 Cheat Menu didn't answer. It needs version 1.1.0 or newer with Norbyte's Script Extender (bin\\DWrite.dll in the game folder).";

    static string Larian => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Larian Studios", "Baldur's Gate 3");
    public static string SaveDir => Path.Combine(Larian, "PlayerProfiles");
    public static string BridgeDir => Path.Combine(Larian, "Script Extender", "K78CheatMenu");

    // The Script Extender beside the game's exe and the mod in the load order.
    public static bool ModInstalled(string gameDir, string? modSettings = null)
    {
        modSettings ??= Path.Combine(SaveDir, "Public", "modsettings.lsx");
        try { return File.Exists(Path.Combine(gameDir, "bin", "DWrite.dll")) && File.Exists(modSettings) && File.ReadAllText(modSettings).Contains(ModUuid); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return false; }
    }

    readonly Dictionary<string, string[]> lists = new(); // items, spells, passives: the same all the time
    string luaRun = "", character = "";
    bool playing;
    List<string> hello = new();

    BG3FileSession(string dir, int answerMs, int pid) : base(dir, answerMs, pid, BG3Game) { }

    public static async Task<BG3FileSession> ConnectAsync(string dir, int waitMs = 120000, int answerMs = 5000, int pid = 0)
    {
        Directory.CreateDirectory(dir);
        var s = new BG3FileSession(dir, answerMs, pid);
        var until = DateTime.UtcNow.AddMilliseconds(waitMs);
        while (true)
        {
            var (status, _, data) = await Task.Run(() => s.Ask("rows", 3000));
            if (status == "ok") { s.hello = data; return s; }
            if (DateTime.UtcNow > until) { s.Dispose(); throw new InvalidOperationException(BG3NoMod); }
            await Task.Delay(1000);
        }
    }

    public override void Start()
    {
        lock (gate) StartSession(BG3Game, Read(hello), State);
    }

    string State => playing ? "Running" : "Loading";

    // S <the Lua's start time> <1 = a character is there>, then the rows
    CheatInfo[] Read(List<string> data)
    {
        var s = data[0].Split('\t');
        (luaRun, playing) = (s[1], s[2] == "1");
        return Rows(data, kinds);
    }

    protected override void Handle(Message m)
    {
        var id = m.CheatId ?? "";
        if (m.Type == "list" && id == InfoId) { Refresh(); return; }
        if (m.Type == "list" && lists.TryGetValue(id, out var known)) { Reply(new Message { Type = "list", CheatId = id, Items = known }); return; }
        if (!playing)
        {
            // The window asks for empty lists every 2 s, and sends its remembered switches again with the hello after the load.
            if (m.Type == "list" || m.Type == "set" && kinds.GetValueOrDefault(id) == "toggle") return;
            throw new ArgumentException("load a save first");
        }
        base.Handle(m);
    }

    // The window asks every 2 s: follows the selected character and notices loads.
    void Refresh()
    {
        var (status, _, data) = Ask("list\t" + InfoId, playing ? answerMs : 1000);
        if (status != "ok") return;
        if (!playing || data[0] != "S\t" + luaRun)
        {
            (status, _, data) = Ask("rows");
            if (status != "ok") return;
            Hello(BG3Game, Read(data), State);
            return;
        }
        var changed = States(data).Where(c => rows[c.Id].Value != c.Value).ToArray(); // the rest stays alone: someone may be typing
        if (changed.Length > 0) Reply(new Message { Type = "state", Cheats = changed });
        Reply(new Message { Type = "list", CheatId = InfoId, Items = data.Where(l => l.StartsWith("I\t")).Select(l => l[2..]).ToArray() });
    }

    protected override (string status, string msg, List<string> data) Ask(string command, int ms = 0)
    {
        var (status, msg, data) = base.Ask(command, ms > 0 ? ms : answerMs);
        if (status is "" or "noload")
        {
            if (playing) { playing = false; Reply(new Message { Type = "paused", Text = State }); }
            return ("noload", msg, data);
        }
        if (data.Find(l => l.StartsWith("C\t")) is { } c) character = c[2..];
        if (data.Count > 0 && data[0] == "T") lists[command["list\t".Length..]] = data.Skip(1).Select(l => l[2..]).ToArray();
        return (status, msg, data);
    }

    // On leaving, a cheat goes off the character it was put on, who need not be the selected one by then.
    protected override string SwitchKey(string id) => character + "\t" + id;
    protected override IEnumerable<string> LeaveCommands() => switched.Count > 0 ? new[] { "off\t" + string.Join("\t", switched) } : Array.Empty<string>();
}
