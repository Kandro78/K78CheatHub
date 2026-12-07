using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Trainer.Core
{
    public static class Backup
    {
        // Copies each save dir into backupsRoot\<game>\<timestamp>\<dir name>[_n]\, keeps the newest `keep`.
        // Only reads the sources. Null when there's nothing to back up, a backup was already made since `since` (this
        // game run's start: reconnects to one run then don't rotate the backups from before it out), or the saves are
        // unchanged since the newest backup (its manifest.txt matches).
        public static string? Run(GameEntry g, string backupsRoot, int keep = 10, DateTime? since = null)
        {
            var dirs = g.SaveDirs.Where(Directory.Exists).ToArray();
            if (dirs.Length == 0) return null;
            var gameRoot = Path.Combine(backupsRoot, g.Name);
            if (since is DateTime start && Directory.Exists(gameRoot)
                && Directory.GetDirectories(gameRoot).Any(d => Directory.GetCreationTime(d) >= start)) return null;
            // Nothing changed since the newest backup (same files, sizes and write times): copying again would only
            // push an older, different backup out of the kept ones (and KCD2 copies ~1 GB each time).
            var manifest = Manifest(dirs, null);
            var newest = Directory.Exists(gameRoot)
                ? Directory.GetDirectories(gameRoot).OrderByDescending(d => Directory.GetCreationTimeUtc(d)).ThenByDescending(d => d, StringComparer.Ordinal).FirstOrDefault() : null;
            var newestManifest = newest == null ? null : Path.Combine(newest, ManifestFile);
            if (newestManifest != null && File.Exists(newestManifest) && File.ReadAllText(newestManifest) == manifest) return null;
            var stamp = DateTime.Now.ToString("yyyy-MM-dd_HH-mm-ss-fff");
            var target = Path.Combine(gameRoot, stamp);
            for (int n = 2; Directory.Exists(target); n++) target = Path.Combine(gameRoot, stamp + "_" + n);
            Directory.CreateDirectory(target);

            var skipped = new List<string>();
            var skippedPaths = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                foreach (var dir in dirs)
                {
                    if (!Directory.Exists(dir)) continue;
                    // Steam cloud folders of different accounts are all called "remote".
                    var name = new DirectoryInfo(dir).Name;
                    var to = Path.Combine(target, name);
                    for (int n = 2; Directory.Exists(to); n++) to = Path.Combine(target, name + "_" + n);
                    CopyDir(dir, to, skipped, skippedPaths);
                }
                if (skipped.Count > 0)
                {
                    File.WriteAllLines(Path.Combine(target, "skipped.txt"), skipped);
                    // Exclude skipped files so a later run backs them up once unlocked.
                    manifest = Manifest(dirs, skippedPaths);
                }
                File.WriteAllText(Path.Combine(target, ManifestFile), manifest);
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

        // Newest backup folder for `g`, its local creation time, and how many locked files were listed in skipped.txt.
        public static (string Path, DateTime Created, int Skipped)? Latest(GameEntry g, string backupsRoot)
        {
            var gameRoot = Path.Combine(backupsRoot, g.Name);
            if (!Directory.Exists(gameRoot)) return null;
            var newest = Directory.GetDirectories(gameRoot)
                .OrderByDescending(d => Directory.GetCreationTimeUtc(d))
                .ThenByDescending(d => d, StringComparer.Ordinal)
                .FirstOrDefault();
            if (newest == null) return null;
            var skippedFile = Path.Combine(newest, "skipped.txt");
            int skipped = File.Exists(skippedFile) ? File.ReadAllLines(skippedFile).Count(l => l.Trim().Length > 0) : 0;
            return (newest, Directory.GetCreationTime(newest), skipped);
        }

        const string ManifestFile = "manifest.txt";

        // One line per save file: source folder index, relative path, size, last write time (UTC ticks).
        static string Manifest(string[] dirs, HashSet<string>? exclude)
        {
            var sb = new System.Text.StringBuilder();
            for (int i = 0; i < dirs.Length; i++)
            {
                var dir = dirs[i];
                string[] files;
                try { files = Directory.GetFiles(dir, "*", SearchOption.AllDirectories); }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException) { continue; }
                foreach (var f in files.OrderBy(p => p, StringComparer.OrdinalIgnoreCase))
                {
                    if (exclude != null && exclude.Contains(f)) continue;
                    try
                    {
                        var fi = new FileInfo(f);
                        sb.Append(i).Append('|').Append(f.Substring(dir.Length)).Append('|').Append(fi.Length).Append('|').Append(fi.LastWriteTimeUtc.Ticks).Append('\n');
                    }
                    catch (Exception e) when (e is IOException or UnauthorizedAccessException) { } // a temp save vanished mid-scan
                }
            }
            return sb.ToString();
        }

        // A file the game holds open (or one the user can't read) is skipped, not fatal: one locked file must not block
        // the connect. Skipped files are listed in skipped.txt in the backup folder.
        static void CopyDir(string from, string to, List<string> skipped, HashSet<string> skippedPaths)
        {
            Directory.CreateDirectory(to);
            string[] files;
            try { files = Directory.GetFiles(from); }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return; }
            foreach (var f in files)
            {
                try { File.Copy(f, Path.Combine(to, Path.GetFileName(f))); }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException)
                {
                    skipped.Add(f + "  (" + e.Message.Trim() + ")");
                    skippedPaths.Add(f);
                }
            }
            string[] sub;
            try { sub = Directory.GetDirectories(from); }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return; }
            foreach (var d in sub) CopyDir(d, Path.Combine(to, Path.GetFileName(d)), skipped, skippedPaths);
        }
    }
}
