using System.Runtime.CompilerServices;
using HarmonyLib;

namespace MonoTarget.Module
{
    public static class Entry
    {
        // The bootstrap's Mono route calls static int M(string), like ExecuteInDefaultAppDomain.
        public static int Start(string arg)
        {
            System.IO.File.AppendAllText(arg, "ran\n");
            return 0;
        }

        // Needs 0Harmony.dll and Trainer.Core.dll, which only sit beside this DLL (as in the app's games\<game>\ folder).
        // Checks what the Unity modules do in the game: a Harmony postfix detours a method on Unity's Mono, and a
        // netstandard2.0 Trainer.Core type loads (through the game's netstandard.dll facade).
        public static int StartWithHarmony(string arg)
        {
            var h = new Harmony("x");
            h.Patch(AccessTools.Method(typeof(Entry), nameof(Target)), postfix: new HarmonyMethod(AccessTools.Method(typeof(Entry), nameof(Postfix))));
            string ran = Target() == 2 ? "ran" : "missed";
            var info = new Trainer.Core.CheatInfo { Id = "Mono", Kind = Trainer.Core.CheatKind.Toggle };
            System.IO.File.AppendAllText(arg, "harmony " + h.Id + " postfix " + ran + " core " + info.Id + "\n");
            return ran == "ran" ? 0 : 5;
        }

        [MethodImpl(MethodImplOptions.NoInlining)]
        public static int Target() => 1;

        static void Postfix(ref int __result) => __result = 2;
    }
}
