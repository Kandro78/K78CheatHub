using TrainerModule;

// What the mod's linked files use from its Plugin.cs, without BepInEx or the IMGUI menu.
namespace VampireCrawlersCheatMenu
{
    internal static class Plugin
    {
        internal static readonly Il2CppLog Logger = new Il2CppLog();
        internal static readonly ConfigEntry<bool> StartMuted = new ConfigEntry<bool>(false);
    }
}
