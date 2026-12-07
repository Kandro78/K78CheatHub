using System;
using System.Linq;
using System.Runtime.InteropServices;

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
            if (appKey.Length == 7 && appKey.StartsWith("NumPad", StringComparison.OrdinalIgnoreCase) && char.IsDigit(appKey[6])) return "Keypad" + appKey[6];
            return appKey;
        }
    }

    // Win32 virtual-key codes for the app's key names: A-Z, D0-D9, NumPad0-9, F1-F24, Insert, Home, End, Delete, PageUp, PageDown.
    public static class Win32Key
    {
        public static int? Vk(string n)
        {
            if (n.Length == 1 && n[0] >= 'A' && n[0] <= 'Z') return n[0];
            if (n.Length == 2 && n[0] == 'D' && char.IsDigit(n[1])) return n[1];
            if (n.Length == 7 && n.StartsWith("NumPad", StringComparison.Ordinal) && char.IsDigit(n[6])) return 0x60 + (n[6] - '0');
            if (n.Length >= 2 && n.Length <= 3 && n[0] == 'F' && int.TryParse(n.Substring(1), out int f) && f >= 1 && f <= 24) return 0x70 + f - 1;
            switch (n)
            {
                case "Insert": return 0x2D;
                case "Home": return 0x24;
                case "End": return 0x23;
                case "Delete": return 0x2E;
                case "PageUp": return 0x21;
                case "PageDown": return 0x22;
                default: return null;
            }
        }

        // Canonical app key name for a Win32 virtual-key code; null for keys the game modules do not poll.
        public static string? FromVk(int vk)
        {
            if (vk >= 'A' && vk <= 'Z') return ((char)vk).ToString();
            if (vk >= '0' && vk <= '9') return "D" + (char)vk;
            if (vk >= 0x60 && vk <= 0x69) return "NumPad" + (vk - 0x60);
            if (vk >= 0x70 && vk <= 0x87) return "F" + (vk - 0x70 + 1);
            switch (vk)
            {
                case 0x2D: return "Insert";
                case 0x24: return "Home";
                case 0x23: return "End";
                case 0x2E: return "Delete";
                case 0x21: return "PageUp";
                case 0x22: return "PageDown";
                default: return null;
            }
        }

        public static bool Foreground(int pid) => pid > 0 && GetWindowThreadProcessId(GetForegroundWindow(), out uint fg) != 0 && fg == (uint)pid;
        public static bool KeyDown(string key) => Vk(key) is int vk && (GetAsyncKeyState(vk) & 0x8000) != 0;

        [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint processId);
        [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vKey);
    }
}
