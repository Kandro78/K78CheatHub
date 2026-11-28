using TrainerModule;

// What the mod's linked files use from its Plugin.cs, without BepInEx or the IMGUI menu.
namespace VampireCrawlersCheatMenu
{
    internal static class Plugin
    {
        // The mod's log goes to games\Vampire Crawlers\module.log beside the module (Il2CppStart.Log), never the game folder.
        internal static readonly ModuleLog Logger = new ModuleLog();

        // In memory only (no BepInEx config): the Run tab's Mute row sets it, Cheats.Tick applies it.
        internal static readonly Setting<bool> StartMuted = new Setting<bool>(false);
    }

    internal sealed class Setting<T>
    {
        public T Value;
        public Setting(T value) { Value = value; }
    }

    internal sealed class ModuleLog
    {
        public void LogInfo(object line) => Il2CppStart.Log("" + line);
        public void LogWarning(object line) => Il2CppStart.Log("warning: " + line);
        public void LogError(object line) => Il2CppStart.LogOnce("error: " + line);
    }
}
