// Test scratch folders in the git-ignored obj\scratch\ on F: (never %TEMP%, which is on the tight C: drive in AppData).
// Wiped once per run, best effort: tests that kill their targets cannot always delete their own folders, so leftovers
// are bounded to one run.
static class Scratch
{
    static readonly string Root = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "obj", "scratch"));

    static Scratch()
    {
        if (!Directory.Exists(Root)) return;
        foreach (var d in Directory.GetDirectories(Root))
            try { Directory.Delete(d, true); } catch (IOException) { } catch (UnauthorizedAccessException) { }
    }

    public static string Dir(string prefix) => Directory.CreateDirectory(Path.Combine(Root, prefix + Guid.NewGuid().ToString("N"))).FullName;
}
