// trainer_keydown's key names (the app's names: F1-F24, A-Z, D0-D9, NumPad0-NumPad9, Insert, Home, End, Delete, PageUp, PageDown).
#include <windows.h>
#include <cstring>
#include <cstdlib>

static int Vk(const char* n)
{
    size_t len = strlen(n);
    if (len == 1 && n[0] >= 'A' && n[0] <= 'Z') return n[0];
    if (len == 2 && n[0] == 'D' && n[1] >= '0' && n[1] <= '9') return n[1];
    if (len == 7 && strncmp(n, "NumPad", 6) == 0 && n[6] >= '0' && n[6] <= '9') return VK_NUMPAD0 + (n[6] - '0');
    if ((len == 2 || len == 3) && n[0] == 'F' && n[1] >= '1' && n[1] <= '9' && (len == 2 || (n[2] >= '0' && n[2] <= '9')))
    {
        int f = atoi(n + 1);
        return f >= 1 && f <= 24 ? VK_F1 + f - 1 : 0;
    }
    static const struct { const char* name; int vk; } named[] = {
        { "Insert", VK_INSERT }, { "Home", VK_HOME }, { "End", VK_END }, { "Delete", VK_DELETE }, { "PageUp", VK_PRIOR }, { "PageDown", VK_NEXT },
    };
    for (auto& k : named) if (strcmp(n, k.name) == 0) return k.vk;
    return 0;
}

// True when the game's window is in front and the key is down; unknown names are never down.
bool KeyDown(const char* name)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid != GetCurrentProcessId()) return false;
    int vk = Vk(name);
    return vk && (GetAsyncKeyState(vk) & 0x8000);
}
