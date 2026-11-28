using UnityEngine;

namespace MagicraftCheatMenu
{
    // Stand-in for the mod's BepInEx plugin class (Plugin.cs is left out of this build): the mod's code uses its log,
    // and its menu window (left out under TRAINER) its three config values. The log goes to the module's log next to
    // the module, never into the game folder; no config file is read or written.
    internal static class Plugin
    {
        public const string Guid = "kandro78.magicraft.cheatmenu";
        public const string Version = "trainer";
        internal static readonly TrainerModule.ManualLogSource Log = new TrainerModule.ManualLogSource();
        // The mod's defaults (Plugin.Awake's Config.Bind); KeyboardShortcut(F1) as its key
        internal static readonly TrainerModule.ConfigEntry<KeyCode> Hotkey = new TrainerModule.ConfigEntry<KeyCode>(KeyCode.F1);
        internal static readonly TrainerModule.ConfigEntry<float> UiScale = new TrainerModule.ConfigEntry<float>(1f);
        internal static readonly TrainerModule.ConfigEntry<bool> PauseWhileOpen = new TrainerModule.ConfigEntry<bool>(true);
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

    // A BepInEx ConfigEntry's Value, kept in memory.
    internal class ConfigEntry<T>
    {
        public T Value;
        public ConfigEntry(T value) { Value = value; }
    }
}
