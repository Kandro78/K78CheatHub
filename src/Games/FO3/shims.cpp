// What the mod's Tabs.cpp and Game.cpp take from the files the module leaves out (Menu.cpp, Lang.cpp, main.cpp): the
// panel never exists, the DirectInput hook is never installed (so MainFrame is never reached), and the texts are the
// mod's English keys (the app is English only). Log (Game.h) is in adapter.cpp, beside the module, not in the game folder.
#include "Menu.h"

const char* T(const char* english) { return english; }

void MainFrame() {}

namespace Panel
{
    void Push(Page) {}
    void Refresh() {}
    void Status(const std::string&) {}
    bool IsOpen() { return false; }
    std::string Title() { return ""; }
    bool BlocksKey(UInt32) { return false; }
    void MouseInput(int, int, int) {}
    // the mod's Settings tab (menu keys, controller) is not a module row
    int PadOpen() { return kPadOpenNone; }
    void SetPadOpen(int) {}
    UInt16 PadConfirm() { return 0x1000; }  // XINPUT_GAMEPAD_A
    void SetPadConfirm(UInt16) {}
}

namespace Settings
{
    int openKey = 0, spawnKey = 0;
    bool skipStartup = false;
    void Save() {}
}
