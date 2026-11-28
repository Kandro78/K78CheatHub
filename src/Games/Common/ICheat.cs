using HarmonyLib;
using Trainer.Core;

namespace TrainerModule
{
    // Toggle: Apply(1, null) every frame while on and running, Off() once when it stops.
    // Number: Apply(value, null) once per change, while running. Action: Apply(0, args) once.
    public interface ICheat
    {
        CheatInfo Info { get; }
        void Patch(Harmony h);
        // Actions: value = verb index, key = the selected list entry; returns what it did, for the app's message line.
        string? Apply(double value, string? args, string? key = null);
        void Off();
        double? Read(); // numbers: the game's current value (shown in the app), null if none
    }

    // List and Info rows: entries "key\tlabel" (Info: label only), parentKey = the parent row's selected key.
    public interface IListSource
    {
        string[] Entries(string? parentKey);
    }

    public interface IGameState
    {
        int NetMode { get; }
        bool GameMenu { get; }
        bool Foreground { get; }
        bool KeyDown(string key);
    }
}
