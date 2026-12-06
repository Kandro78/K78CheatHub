using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using HarmonyLib;

namespace TrainerModule
{
    internal static class ModuleCommon
    {
        static readonly HashSet<string> logged = new HashSet<string>();

        public static void LogOnce(string line)
        {
            lock (logged) if (!logged.Add(line)) return;
            Log(line);
        }

        // Next to the module in the app's folder, never in the game folder.
        public static void Log(string line, string? dir = null)
        {
            try
            {
                dir ??= Path.GetDirectoryName(typeof(ModuleCommon).Assembly.Location) ?? ".";
                File.AppendAllText(Path.Combine(dir, "module.log"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss ") + line + Environment.NewLine);
            }
            catch (Exception) { }
        }

        public static int Start(string harmonyId, string? pipeName, Func<Harmony, string, Host> build, Action? onFail = null)
        {
            try
            {
                if (pipeName == null) throw new ArgumentException("no pipe name");
                return ModuleStart.Run(() =>
                {
                    var harmony = new Harmony(harmonyId);
                    try { return build(harmony, pipeName); }
                    catch
                    {
#if NET6_0 && TRAINER && !NET7_0_OR_GREATER
                        harmony.UnpatchSelf();
#else
                        harmony.UnpatchAll(harmony.Id);
#endif
                        onFail?.Invoke();
                        throw;
                    }
                });
            }
            catch (Exception e)
            {
                try { Log("start failed: " + e); } catch (Exception) { }
                return 2;
            }
        }

        public static int Verb(double v, int count)
        {
            int i = (int)v;
            if (i < 0 || i >= count) throw new ArgumentException("unknown button");
            return i;
        }

        public static T Pick<T>(IList<T> list, string? key)
        {
            if (key == null) throw new ArgumentException("pick an entry first");
            if (!int.TryParse(key, NumberStyles.Integer, CultureInfo.InvariantCulture, out int i) || i < 0 || i >= list.Count)
                throw new InvalidOperationException("the list changed, pick the entry again");
            return list[i];
        }
    }

    // The three BepInEx ManualLogSource calls the mods make.
    internal sealed class ManualLogSource
    {
        public void LogInfo(object data) => ModuleCommon.Log("mod: " + data);
        public void LogWarning(object data) => ModuleCommon.Log("mod warning: " + data);
        public void LogError(object data) => ModuleCommon.Log("mod error: " + data);
    }

    // A BepInEx ConfigEntry's Value, kept in memory.
    internal sealed class ConfigEntry<T>
    {
        public T Value;
        public ConfigEntry(T value) { Value = value; }
    }
}
