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
