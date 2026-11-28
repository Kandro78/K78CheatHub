// What the mod's Game.cpp takes from the files the module leaves out (Menu.cpp, Lang.cpp, Preview.cpp, main.cpp): no
// menu movie, no 3D preview, English texts (the app is English only). Console lines go to the game's own console execute
// function, the one the console movie's executeCommand (Console::Invoke index 0) jumps to (task report).
#include "Menu.h"
#include "Lang.h"
#include "Preview.h"
#include "f4se/GameAPI.h"
#include <stdexcept>

const char* Lang::T(const char* english) { return english; }

namespace Menu
{
    // on the frame thread only (rows and steps); queued by the game and run later in the same frame
    bool Console(const char* command)
    {
        if (!*g_console) throw std::runtime_error("the console is not ready");
        reinterpret_cast<void (*)(const char*)>(RelocationManager::s_baseAddr + 0x1036250)(command);
        return true;
    }
    void FlushConsole() {}
    void Open() {}
    void Close() {}
    bool IsOpen() { return false; }
    void CycleTab(int) {}
    bool UsingPad() { return false; }
}

void Preview::Show(TESForm*) {}
