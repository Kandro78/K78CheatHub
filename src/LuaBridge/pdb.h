// Symbol lookup in a module's own PDB (games that link Lua statically and ship the PDB, e.g. Hades' EngineWin64s.pdb).
// Uses Windows' own System32\dbghelp.dll with the module's folder as the only search path: no symbol server, nothing
// downloaded or written. Read only: the module file is mapped by DbgHelp, never executed through this.
#pragma once
#include <windows.h>
#include <string>

class PdbSymbols
{
public:
    // Loads the symbols of the module file `path` as if it were mapped at `base`. Returns "" or what went wrong.
    std::string Open(const std::wstring& path, DWORD64 base);
    // The address of a public or function symbol, or nullptr.
    void* Find(const char* name);
    ~PdbSymbols();

private:
    HMODULE dbghelp = nullptr;
    HANDLE session = nullptr;
    DWORD64 loaded = 0;
};
