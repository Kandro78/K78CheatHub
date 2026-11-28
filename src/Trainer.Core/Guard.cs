namespace Trainer.Core
{
    public enum GuardState { Running, TitleScreen, Multiplayer }

    public static class Guard
    {
        // Cheats apply only in Running; netMode 0 = single player.
        public static GuardState Evaluate(int netMode, bool gameMenu) =>
            netMode != 0 ? GuardState.Multiplayer : gameMenu ? GuardState.TitleScreen : GuardState.Running;

        // Injecting before the game has set up (Terraria: Program.SavePath before the window exists)
        // can kill its static constructors, so wait for the main window and the game's minimum process age
        // (GameEntry.InjectAfter: Bannerlord and the Unity games show their window long before the main menu).
        public static bool ReadyToInject(bool hasMainWindow, System.TimeSpan processAge, System.TimeSpan minAge) =>
            hasMainWindow && processAge >= minAge;
    }
}
