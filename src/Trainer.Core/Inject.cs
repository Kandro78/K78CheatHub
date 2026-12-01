using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace Trainer.Core
{
    // Picks the injector and bootstrap that match a game process's bitness.
    public static class Inject
    {
        public enum Arch { X86, X64 }

        [DllImport("kernel32", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
        [DllImport("kernel32", SetLastError = true)] static extern bool IsWow64Process(IntPtr h, out bool wow);
        [DllImport("kernel32", SetLastError = true)] static extern bool CloseHandle(IntPtr h);

        const uint QueryLimited = 0x1000;

        // A 32-bit process on 64-bit Windows is WOW64; a 32-bit OS is not supported.
        public static Arch ArchOf(int pid)
        {
            var h = OpenProcess(QueryLimited, false, pid);
            if (h == IntPtr.Zero)
            {
                var err = Marshal.GetLastWin32Error();
                if (err == 87) throw new ArgumentException("process " + pid + " not found"); // ERROR_INVALID_PARAMETER
                throw new Win32Exception(err);
            }
            try
            {
                if (!IsWow64Process(h, out var wow)) throw new Win32Exception();
                return wow ? Arch.X86 : Arch.X64;
            }
            finally { CloseHandle(h); }
        }

        public static (string injector, string bootstrap) Paths(string appDir, Arch a) =>
            a == Arch.X86
                ? (Path.Combine(appDir, "Injector.exe"), Path.Combine(appDir, "x86", "Bootstrap.dll"))
                : (Path.Combine(appDir, "Injector64.exe"), Path.Combine(appDir, "x64", "Bootstrap.dll"));

        // The module folder for the running exe: games\<Name>\old\<stamp>[ label]\ when a module was kept for that exe
        // build (e.g. "old\6602D59D 1.0.68"), else games\<Name>\ (the current module, which refuses a build it doesn't know).
        // shortcut: keyed on the main exe only, so games whose patches leave the exe alone (Unity, Lua) always get the
        // current module; add a second key when one of those needs a kept version.
        public static string ModuleDir(string appDir, string gameName, string? exePath)
        {
            var dir = Path.Combine(appDir, "games", gameName);
            var old = Path.Combine(dir, "old");
            var stamp = exePath == null || !Directory.Exists(old) ? null : PeStamp(exePath);
            if (stamp == null) return dir;
            var kept = Directory.GetDirectories(old, stamp + "*");
            return kept.Length > 0 ? kept[0] : dir;
        }

        // The exe's PE TimeDateStamp as 8 hex digits (what the native modules check); null if unreadable or not a PE.
        public static string? PeStamp(string exePath)
        {
            try
            {
                using var f = new FileStream(exePath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var r = new BinaryReader(f);
                if (f.Length < 0x40 || r.ReadUInt16() != 0x5A4D) return null; // "MZ"
                f.Position = 0x3C;
                var nt = r.ReadInt32();
                if (nt < 0 || nt + 12 > f.Length) return null;
                f.Position = nt;
                if (r.ReadUInt32() != 0x4550) return null; // "PE\0\0"
                f.Position = nt + 8;
                return r.ReadUInt32().ToString("X8");
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { return null; }
        }

        // The bootstrap reads inject.txt next to itself (first injection only).
        public static void WriteConfig(string bootstrapPath, string moduleDll, string type, string method, string arg) =>
            File.WriteAllLines(Path.Combine(Path.GetDirectoryName(bootstrapPath), "inject.txt"),
                new[] { moduleDll, type, method, arg }, new UTF8Encoding(false));
    }
}
