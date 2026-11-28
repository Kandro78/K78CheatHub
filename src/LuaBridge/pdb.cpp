#include "pdb.h"
#include <dbghelp.h>

// Loaded by full path: the game may ship its own dbghelp.dll, and a name-only load would return that one.
// The DLL is freed again in the destructor, so the game's own later load of "dbghelp.dll" is not affected.
static HMODULE LoadSystemDbgHelp()
{
    wchar_t dir[MAX_PATH];
    UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    if (!n || n >= MAX_PATH) return nullptr;
    return LoadLibraryExW((std::wstring(dir) + L"\\dbghelp.dll").c_str(), nullptr, 0);
}

template <class F> static F Get(HMODULE m, const char* name) { return (F)(void*)GetProcAddress(m, name); }

std::string PdbSymbols::Open(const std::wstring& path, DWORD64 base)
{
    if (!(dbghelp = LoadSystemDbgHelp())) return "cannot load System32\\dbghelp.dll";
    auto setOptions = Get<DWORD(WINAPI*)(DWORD)>(dbghelp, "SymSetOptions");
    auto init = Get<BOOL(WINAPI*)(HANDLE, PCWSTR, BOOL)>(dbghelp, "SymInitializeW");
    auto load = Get<DWORD64(WINAPI*)(HANDLE, HANDLE, PCWSTR, PCWSTR, DWORD64, DWORD, PMODLOAD_DATA, DWORD)>(dbghelp, "SymLoadModuleExW");
    auto info = Get<BOOL(WINAPI*)(HANDLE, DWORD64, PIMAGEHLP_MODULEW64)>(dbghelp, "SymGetModuleInfoW64");
    if (!setOptions || !init || !load || !info || !Get<void*>(dbghelp, "SymFromName")) return "dbghelp.dll lacks Sym* functions";

    // No symbol server, no _NT_SYMBOL_PATH, no prompts; only a PDB that matches the module exactly.
    setOptions(SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_NO_PROMPTS | SYMOPT_IGNORE_NT_SYMPATH | SYMOPT_EXACT_SYMBOLS
        | SYMOPT_DISABLE_SYMSRV_AUTODETECT);
    std::wstring folder = path.substr(0, path.find_last_of(L"\\/"));
    HANDLE token = (HANDLE)this; // any unique value when no process is invaded
    if (!init(token, folder.c_str(), FALSE)) return "SymInitialize error " + std::to_string(GetLastError());
    session = token;
    if (!(loaded = load(session, nullptr, path.c_str(), nullptr, base, 0, nullptr, 0)))
        return "SymLoadModuleEx error " + std::to_string(GetLastError());
    IMAGEHLP_MODULEW64 m{}; m.SizeOfStruct = sizeof m;
    if (!info(session, loaded, &m) || m.SymType != SymPdb) return "no matching PDB next to the module";
    return "";
}

void* PdbSymbols::Find(const char* name)
{
    if (!loaded) return nullptr;
    auto fromName = Get<BOOL(WINAPI*)(HANDLE, PCSTR, PSYMBOL_INFO)>(dbghelp, "SymFromName");
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256]{};
    auto* s = (SYMBOL_INFO*)buf;
    s->SizeOfStruct = sizeof(SYMBOL_INFO);
    s->MaxNameLen = 255;
    if (!fromName(session, name, s) || s->ModBase != loaded) return nullptr;
    return (void*)(uintptr_t)s->Address;
}

PdbSymbols::~PdbSymbols()
{
    if (session) if (auto cleanup = Get<BOOL(WINAPI*)(HANDLE)>(dbghelp, "SymCleanup")) cleanup(session);
    if (dbghelp) FreeLibrary(dbghelp);
}
