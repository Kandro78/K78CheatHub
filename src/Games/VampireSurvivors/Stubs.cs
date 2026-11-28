using TrainerModule;

// What the mod's linked files use from its Plugin.cs, Menu.cs and GameLook.cs, without BepInEx or the IMGUI menu.
namespace VampireSurvivorsCheatMenu
{
    internal static class Plugin
    {
        // The mod's log goes to games\Vampire Survivors\module.log beside the module (Il2CppStart.Log), never the game folder.
        internal static readonly ModuleLog Logger = new ModuleLog();

        // In memory only: no BepInEx config file is read or written. Saved stats and builds last until the game closes.
        internal static readonly Setting<string> SavedBuild = new Setting<string>("");
        internal static readonly Setting<string> SavedStats = new Setting<string>("");
        // The mod's character editor (1.5.3) has no app rows: empty, so CharacterEdits leaves the game's character data as it is.
        internal static readonly Setting<string> CharacterEditsText = new Setting<string>("");

        // No achievement guard (the user's choice): off, and the mod's achievement patches are left out under TRAINER.
        internal static readonly Setting<bool> BlockAchievements = new Setting<bool>(false);
        // Weapon opacity (1.6.0): in memory only, like the rest; 1 = the game's own look.
        internal static readonly Setting<float> WeaponOpacity = new Setting<float>(1f);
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

    // The app has no in-game menu, so the game is never held paused by it.
    internal static class Menu
    {
        public static bool PausingGame => false;
    }

    // Item and enemy icons are only drawn by the mod's menu: none are cut.
    internal static class GameLook
    {
        public static UnityEngine.Texture2D Cut(UnityEngine.Texture2D texture, UnityEngine.Rect rect) => null;
    }
}
