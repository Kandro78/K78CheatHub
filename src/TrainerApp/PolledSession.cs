using System.Diagnostics;
using System.IO;
using Trainer.Core;

namespace TrainerApp;

// Shared serialized queue, hotkey polling, and file cleanup for sessions that talk to an in-game mod through files
// (G1RSlotSession, ORFileSession) instead of an injected pipe module.
public abstract class PolledSession : IDisposable
{
    public event Action<Message>? Received;
    public event Action? Disconnected;

    protected readonly string dir;
    protected readonly int answerMs;
    protected readonly object gate = new();
    protected readonly Dictionary<string, CheatInfo> rows = new();
    readonly int pid;
    readonly object queue = new(); // not gate: the window must not wait while a command waits for the game
    Task tail = Task.CompletedTask;
    protected long seq = DateTime.UtcNow.Ticks / 10_000; // never repeats a number an earlier run left in the file
    protected bool closed, lost;
    Dictionary<string, string> hotkeys = new();
    readonly HashSet<string> held = new();
    Timer? keyTimer;

    protected PolledSession(string dir, int answerMs, int pid)
    {
        this.dir = dir;
        this.answerMs = answerMs;
        this.pid = pid;
    }

    protected void StartSession(string game, CheatInfo[] cheats, string state = "Running")
    {
        Hello(game, cheats, state);
        if (pid > 0) keyTimer = new Timer(_ => PollKeys(), null, 50, 50);
    }

    protected void Hello(string game, CheatInfo[] cheats, string state)
    {
        foreach (var c in cheats) rows[c.Id] = c;
        Reply(new Message { Type = "hello", Game = game, Version = "Cheat Menu bridge", Cheats = cheats });
        Reply(new Message { Type = "paused", Text = state });
    }

    public void Send(Message m)
    {
        lock (queue) tail = tail.ContinueWith(_ => Dispatch(m), TaskScheduler.Default);
    }

    void Dispatch(Message m)
    {
        try
        {
            lock (gate)
            {
                if (closed || lost) return;
                if (m.Type == "hotkeys")
                {
                    hotkeys = m.Hotkeys != null ? new Dictionary<string, string>(m.Hotkeys) : new();
                    held.Clear();
                    return;
                }
                Handle(m);
            }
        }
        catch (ArgumentException e)
        {
            // the window has flipped the switch already
            if (m.Type == "set" && rows.TryGetValue(m.CheatId ?? "", out var c) && c.Kind == CheatKind.Toggle) Reply(new Message { Type = "state", Cheats = new[] { c } });
            Reply(new Message { Type = "error", CheatId = m.CheatId, Text = e.Message });
        }
        catch (IOException) { Lost(); }
    }

    protected abstract void Handle(Message m);

    void PollKeys()
    {
        List<Message>? fire = null;
        if (!Monitor.TryEnter(gate)) return; // a command waits for the game: the 50 ms ticks must not pile up
        try
        {
            if (closed || lost || hotkeys.Count == 0) return;
            bool fg = Win32Key.Foreground(pid);
            foreach (var (id, key) in hotkeys)
            {
                if (!fg || !Win32Key.KeyDown(key)) { held.Remove(id); continue; }
                if (!held.Add(id) || !rows.TryGetValue(id, out var c) || c.Broken) continue;
                if (c.Kind == CheatKind.Toggle) (fire ??= new()).Add(new Message { Type = "set", CheatId = id, Value = c.Value == 0 ? 1 : 0 });
                else if (c.Kind == CheatKind.Action) (fire ??= new()).Add(new Message { Type = "action", CheatId = id, Value = 0 });
            }
        }
        finally { Monitor.Exit(gate); }
        if (fire != null) foreach (var m in fire) Send(m);
    }

    protected void WriteSlot(string fileName, byte[] bytes)
    {
        // In place, one write: a sandboxed test runner only reaches the real file by overwriting.
        for (int tries = 1; ; tries++)
        {
            try { File.WriteAllBytes(Path.Combine(dir, fileName), bytes); return; }
            catch (IOException) when (tries < 10) { Thread.Sleep(50); }
        }
    }

    protected void Reply(Message m)
    {
        if (m.Type == "state" && m.Cheats != null)
            foreach (var s in m.Cheats)
                if (rows.TryGetValue(s.Id, out var c)) c.Value = s.Value;
        Received?.Invoke(m);
    }

    protected static string GamePaused => L.T("The game is paused or loading. Nothing was changed, try again once it runs.");

    protected bool GameRuns()
    {
        if (pid <= 0) return false;
        try { using var p = Process.GetProcessById(pid); return !p.HasExited; }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException) { return false; }
    }

    protected void Lost()
    {
        lock (gate) { if (closed || lost) return; lost = true; }
        Disconnected?.Invoke();
    }

    protected void FinishDispose(params string[] files)
    {
        keyTimer?.Dispose();
        keyTimer = null;
        closed = true;
        foreach (var n in files)
            for (int tries = 1; tries <= 10; tries++) // the game may be reading it this moment
            {
                try { File.Delete(Path.Combine(dir, n)); break; }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Thread.Sleep(50); }
            }
    }

    public abstract void Dispose();
}
