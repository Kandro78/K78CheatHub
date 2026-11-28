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

        // The bootstrap reads inject.txt next to itself (first injection only).
        public static void WriteConfig(string bootstrapPath, string moduleDll, string type, string method, string arg) =>
            File.WriteAllLines(Path.Combine(Path.GetDirectoryName(bootstrapPath), "inject.txt"),
                new[] { moduleDll, type, method, arg }, new UTF8Encoding(false));
    }
}
