using TrainerModule;

// What the mod's linked files use from its Plugin.cs, Menu.cs and GameLook.cs, without BepInEx or the IMGUI menu.
namespace VampireSurvivorsCheatMenu
{
    internal static class Plugin
    {
        internal static readonly Il2CppLog Logger = new Il2CppLog();
        internal static readonly ConfigEntry<string> SavedBuild = new ConfigEntry<string>("");
        internal static readonly ConfigEntry<string> SavedStats = new ConfigEntry<string>("");
        internal static readonly ConfigEntry<string> CharacterEditsText = new ConfigEntry<string>("");
        internal static readonly ConfigEntry<bool> BlockAchievements = new ConfigEntry<bool>(false);
        internal static readonly ConfigEntry<float> WeaponOpacity = new ConfigEntry<float>(1f);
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
