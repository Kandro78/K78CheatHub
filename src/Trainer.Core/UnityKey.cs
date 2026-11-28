using System.Linq;

namespace Trainer.Core
{
    public static class UnityKey
    {
        // The app's key names (XNA/WPF: D1, NumPad1) as Unity KeyCode names (Alpha1, Keypad1); other names pass
        // through for Enum.TryParse. null for names TryParse would misread: numbers ("1" is KeyCode value 1), flag lists.
        public static string? Name(string appKey)
        {
            if (appKey.Length == 0 || !char.IsLetter(appKey[0]) || !appKey.All(char.IsLetterOrDigit)) return null;
            if (appKey.Length == 2 && (appKey[0] == 'D' || appKey[0] == 'd') && char.IsDigit(appKey[1])) return "Alpha" + appKey[1];
            if (appKey.Length == 7 && appKey.StartsWith("NumPad", System.StringComparison.OrdinalIgnoreCase) && char.IsDigit(appKey[6])) return "Keypad" + appKey[6];
            return appKey;
        }
    }
}
