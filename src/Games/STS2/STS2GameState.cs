using System;
using CheatMenu;
using Godot;
using MegaCrit.Sts2.Core.Runs;
using Trainer.Core;

namespace TrainerModule
{
    // Read by the host inside Tick, on the main thread.
    public class STS2GameState : IGameState
    {
        public int NetMode => Cheats.InMultiplayer ? 1 : 0; // the mod's own check; its Tick also resets every cheat there
        public bool GameMenu => !RunManager.Instance.IsInProgress; // main menu: actions answer "Start or continue a run"
        public bool Foreground => DisplayServer.WindowIsFocused();
        public bool KeyDown(string key) => GodotKey(key) is Key k && Input.IsPhysicalKeyPressed(k);

        // The app's key names (WPF: A, F5, D1, NumPad1) as Godot Keys (A, F5, Key1, Kp1); null for unknown names.
        internal static Key? GodotKey(string appKey)
        {
            string? n = UnityKey.Name(appKey); // D1 -> Alpha1, NumPad1 -> Keypad1, numbers and flag lists -> null
            if (n == null) return null;
            if (n.StartsWith("Alpha")) n = "Key" + n.Substring(5);
            else if (n.StartsWith("Keypad")) n = "Kp" + n.Substring(6);
            return Enum.TryParse<Key>(n, true, out var k) ? k : null;
        }
    }
}
