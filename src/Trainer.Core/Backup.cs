using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Trainer.Core
{
    public static class Backup
    {
        // Copies each save dir into backupsRoot\<game>\<timestamp>\<dir name>[_n]\, keeps the newest `keep`.
        // Only reads the sources. Null when there's nothing to back up, or a backup was already made since `since` (this
        // game run's start): reconnects to one run then don't rotate the backups from before it out.
        public static string? Run(GameEntry g, string backupsRoot, int keep = 10, DateTime? since = null)
        {
            if (!g.SaveDirs.Any(Directory.Exists)) return null;
            var gameRoot = Path.Combine(backupsRoot, g.Name);
            if (since is DateTime start && Directory.Exists(gameRoot)
                && Directory.GetDirectories(gameRoot).Any(d => Directory.GetCreationTime(d) >= start)) return null;
            var stamp = DateTime.Now.ToString("yyyy-MM-dd_HH-mm-ss-fff");
            var target = Path.Combine(gameRoot, stamp);
            for (int n = 2; Directory.Exists(target); n++) target = Path.Combine(gameRoot, stamp + "_" + n);
            Directory.CreateDirectory(target);

            var skipped = new List<string>();
            try
            {
                foreach (var dir in g.SaveDirs.Where(Directory.Exists))
                {
                    // Steam cloud folders of different accounts are all called "remote".
                    var name = new DirectoryInfo(dir).Name;
                    var to = Path.Combine(target, name);
                    for (int n = 2; Directory.Exists(to); n++) to = Path.Combine(target, name + "_" + n);
                    CopyDir(dir, to, skipped);
                }
                if (skipped.Count > 0) File.WriteAllLines(Path.Combine(target, "skipped.txt"), skipped);
            }
            catch
            {
                Directory.Delete(target, true); // a half backup must not count toward the kept ones
                throw;
            }

            foreach (var old in Directory.GetDirectories(gameRoot).OrderByDescending(d => Directory.GetCreationTimeUtc(d)).ThenByDescending(d => d, StringComparer.Ordinal).Skip(keep))
                Directory.Delete(old, true);
            return target;
        }

        // A file the game holds open (or one the user can't read) is skipped, not fatal: one locked file must not block
        // the connect. Skipped files are listed in skipped.txt in the backup folder.
        static void CopyDir(string from, string to, List<string> skipped)
        {
            Directory.CreateDirectory(to);
            foreach (var f in Directory.GetFiles(from))
            {
                try { File.Copy(f, Path.Combine(to, Path.GetFileName(f))); }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException) { skipped.Add(f + "  (" + e.Message.Trim() + ")"); }
            }
            foreach (var d in Directory.GetDirectories(from)) CopyDir(d, Path.Combine(to, Path.GetFileName(d)), skipped);
        }
    }
}
