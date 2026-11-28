using BepInEx;
using BepInEx.Unity.IL2CPP;

namespace TrainerModule
{
    // The hub's route: BepInEx (the player's own install) loads this from BepInEx\plugins\Kandro78CheatHub; the module then
    // runs on BepInEx's runtime and interop assemblies, and the app connects to its pipe. BepInEx skips it beside the
    // Vampire Crawlers Cheat Menu mod, which would patch every cheat twice.
    [BepInPlugin("kandro78.cheathub.vampirecrawlers", "Kandro78 Cheat Hub (Vampire Crawlers)", "1.0.0")]
    [BepInIncompatibility("kandro78.vampirecrawlers.cheatmenu")]
    public sealed class HubPlugin : BasePlugin
    {
        public override void Load() => Il2CppPlugin.Start(() => new Entry(), Native.PerFrame);
    }
}
