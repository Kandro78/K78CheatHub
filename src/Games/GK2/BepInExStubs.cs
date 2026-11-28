namespace GK2CheatMenu
{
    // Stand-in for the mod's BepInEx plugin class (Plugin.cs is left out of this build): the mod's code only uses
    // its log and constants. The log goes to the module's log next to the module, never into the game folder.
    internal static class Plugin
    {
        public const string Guid = "kandro78.gk2.cheatmenu";
        public const string Version = "trainer";
        internal static readonly TrainerModule.ManualLogSource Log = new TrainerModule.ManualLogSource();
    }
}

namespace TrainerModule
{
    // The three BepInEx ManualLogSource calls the mod makes.
    internal class ManualLogSource
    {
        public void LogInfo(object data) => Entry.Log("mod: " + data);
        public void LogWarning(object data) => Entry.Log("mod warning: " + data);
        public void LogError(object data) => Entry.Log("mod error: " + data);
    }
}
