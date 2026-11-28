using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.Loader;

namespace TrainerModule
{
    // The coreclr route's hand-off (also linked into tests\CoreClrTarget.Module). hdt_load_assembly puts the module into
    // the Default ALC, but Godot may run the game assembly in an isolated ALC (hdt_load_assembly_and_get_function_pointer),
    // and a module in Default would then bind a second, unused sts2.dll from the TPA. This stub finds the ALC that holds
    // the game assembly (as STS2's own ModManager does with GetLoadContext; Default when none or when that is it), loads
    // the module there and calls its Entry.Start(string) by reflection. It touches only base library types, so nothing
    // can fail to resolve before its catch: an exception escaping [UnmanagedCallersOnly] ends the game.
    static class AlcStart
    {
        // 0 started, 1 already running, else failed. dlls: file names beside this module, in load order (dependencies
        // first); the last one holds entryType.
        internal static int Run(IntPtr utf8Arg, string gameAssembly, string entryType, params string[] dlls)
        {
            string dir = "";
            try
            {
                dir = Path.GetDirectoryName(typeof(AlcStart).Assembly.Location)!;
                var all = AssemblyLoadContext.All.ToList();
                var alc = all.FirstOrDefault(c => c.Assemblies.Any(a => a.GetName().Name == gameAssembly));
                Log(dir, alc != null ? $"context {alc.Name} (holds {gameAssembly})"
                    : $"context Default ({gameAssembly} not found; seen: {string.Join(", ", all.Select(c => c.Name))})");
                alc ??= AssemblyLoadContext.Default;

                Assembly? last = null;
                foreach (var dll in dlls)
                {
                    var name = Path.GetFileNameWithoutExtension(dll);
                    last = alc.Assemblies.FirstOrDefault(a => a.GetName().Name == name) // a second inject, or Default
                        ?? alc.LoadFromAssemblyPath(Path.Combine(dir, dll));
                }
                var start = last!.GetType(entryType, throwOnError: true)!.GetMethod("Start", new[] { typeof(string) })
                    ?? throw new MissingMethodException(entryType, "Start(string)");
                return (int)start.Invoke(null, new object?[] { Marshal.PtrToStringUTF8(utf8Arg) })!;
            }
            catch (Exception e)
            {
                try { Log(dir, "start failed: " + e); } catch (Exception) { } // e.ToString() runs outside Log's catch
                return 2;
            }
        }

        static void Log(string dir, string line)
        {
            try { File.AppendAllText(Path.Combine(dir, "module.log"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss ") + line + Environment.NewLine); }
            catch (Exception) { } // runs inside the catch above
        }
    }
}

