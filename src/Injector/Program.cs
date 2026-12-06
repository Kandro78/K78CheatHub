// Injector.exe / Injector64.exe <pid> <bootstrapDllPath>
// Loads the bootstrap DLL into a process via CreateRemoteThread + LoadLibraryW.
// Built twice (x86 and x64) from this file; the helper must match the target's bitness so kernel32's
// LoadLibraryW sits at the same address in the target.
// Exit codes: 0 injected, 2 already loaded, 3 process not found, 4 target bitness differs from this build, 5 access denied / thread failed, 1 bad arguments.
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;

static class Program
{
    const uint ProcessAccess = 0x0002 | 0x0400 | 0x0008 | 0x0010 | 0x0020; // CREATE_THREAD | QUERY_INFORMATION | VM_OPERATION | VM_READ | VM_WRITE
    const uint MemCommitReserve = 0x3000, MemRelease = 0x8000, PageReadWrite = 0x04;

    [DllImport("kernel32", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32", SetLastError = true)] static extern bool IsWow64Process(IntPtr h, out bool wow);
    [DllImport("kernel32", SetLastError = true)] static extern IntPtr VirtualAllocEx(IntPtr h, IntPtr addr, UIntPtr size, uint type, uint protect);
    [DllImport("kernel32", SetLastError = true)] static extern bool VirtualFreeEx(IntPtr h, IntPtr addr, UIntPtr size, uint type);
    [DllImport("kernel32", SetLastError = true)] static extern bool WriteProcessMemory(IntPtr h, IntPtr addr, byte[] data, UIntPtr size, out UIntPtr written);
    [DllImport("kernel32", SetLastError = true)] static extern IntPtr CreateRemoteThread(IntPtr h, IntPtr attr, UIntPtr stack, IntPtr start, IntPtr param, uint flags, IntPtr id);
    [DllImport("kernel32", SetLastError = true)] static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("kernel32", SetLastError = true)] static extern bool GetExitCodeThread(IntPtr h, out uint code);
    [DllImport("kernel32", SetLastError = true)] static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern IntPtr GetModuleHandleW(string name);
    [DllImport("kernel32", CharSet = CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr mod, string name);

    static int Fail(int code, string why) { Console.WriteLine(why); return code; }

    static int Main(string[] args)
    {
        if (args.Length != 2 || !int.TryParse(args[0], out var pid)) return Fail(1, "usage: Injector[64].exe <pid> <bootstrapDllPath>");
        var dll = Path.GetFullPath(args[1]);

        Process target;
        try { target = Process.GetProcessById(pid); }
        catch (ArgumentException) { return Fail(3, $"process {pid} not found"); }

        var h = OpenProcess(ProcessAccess, false, pid);
        if (h == IntPtr.Zero) return Fail(5, "OpenProcess: " + new Win32Exception().Message);
        try
        {
            if (!IsWow64Process(h, out var wow)) return Fail(5, "IsWow64Process: " + new Win32Exception().Message);
            if (wow == Environment.Is64BitProcess) return Fail(4, Environment.Is64BitProcess ? "target is not a 64-bit process" : "target is not a 32-bit process");

            try
            {
                if (target.Modules.Cast<ProcessModule>().Any(m => string.Equals(m.ModuleName, Path.GetFileName(dll), StringComparison.OrdinalIgnoreCase)))
                    return Fail(2, "already loaded");
            }
            catch (Win32Exception e) { return Fail(5, "reading modules: " + e.Message); }

            var bytes = Encoding.Unicode.GetBytes(dll + "\0");
            var size = (UIntPtr)bytes.Length;
            var mem = VirtualAllocEx(h, IntPtr.Zero, size, MemCommitReserve, PageReadWrite);
            if (mem == IntPtr.Zero) return Fail(5, "VirtualAllocEx: " + new Win32Exception().Message);
            bool stillLoading = false; // LoadLibraryW may still read the path: leak its few bytes instead of freeing them
            try
            {
                if (!WriteProcessMemory(h, mem, bytes, size, out _)) return Fail(5, "WriteProcessMemory: " + new Win32Exception().Message);
                var loadLibrary = GetProcAddress(GetModuleHandleW("kernel32.dll"), "LoadLibraryW");
                var thread = CreateRemoteThread(h, IntPtr.Zero, UIntPtr.Zero, loadLibrary, mem, 0, IntPtr.Zero);
                if (thread == IntPtr.Zero) return Fail(5, "CreateRemoteThread: " + new Win32Exception().Message);
                try
                {
                    if (WaitForSingleObject(thread, 15000) != 0) { stillLoading = true; return Fail(5, "LoadLibraryW timed out"); }
                    GetExitCodeThread(thread, out var module);
                    if (module != 0) return Fail(0, "injected");
                    // GetExitCodeThread returns only the low 32 bits of HMODULE; check Modules on a 4 GB-aligned x64 base.
                    target.Refresh();
                    return target.Modules.Cast<ProcessModule>().Any(m => string.Equals(m.ModuleName, Path.GetFileName(dll), StringComparison.OrdinalIgnoreCase))
                        ? Fail(0, "injected") : Fail(5, "LoadLibraryW failed in the target");
                }
                finally { CloseHandle(thread); }
            }
            finally { if (!stillLoading) VirtualFreeEx(h, mem, UIntPtr.Zero, MemRelease); }
        }
        finally { CloseHandle(h); }
    }
}
