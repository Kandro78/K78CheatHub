// Refuse checks: the exe's version and the loaded modules against the module's lists ('*' wildcards, any case).
#include <windows.h>
#include <psapi.h>
#include <cwctype>
#include "host.h"

namespace se
{
    // '*' matches any run of characters (also none); everything else one character, case-insensitive.
    static bool Match(const wchar_t* s, const wchar_t* p)
    {
        if (*p == L'*') return Match(s, p + 1) || (*s && Match(s + 1, p));
        if (!*p) return !*s;
        return *s && towlower(*s) == towlower(*p) && Match(s + 1, p + 1);
    }

    bool VersionAllowed(const std::wstring& found, const Refuse& r)
    {
        for (auto& v : r.exeVersions) if (Match(found.c_str(), v.c_str())) return true;
        return false;
    }

    std::optional<std::wstring> BlockedModuleLoaded(const std::vector<std::wstring>& loaded, const Refuse& r)
    {
        for (auto& m : loaded)
            for (auto& b : r.blockedModules)
                if (Match(m.c_str(), b.c_str())) return m;
        return std::nullopt;
    }

    std::wstring ExeVersion()
    {
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        DWORD size = GetFileVersionInfoSizeW(path, nullptr);
        if (!size) return L"";
        std::vector<char> data(size);
        VS_FIXEDFILEINFO* fi = nullptr;
        UINT len = 0;
        if (!GetFileVersionInfoW(path, 0, size, data.data()) || !VerQueryValueW(data.data(), L"\\", (void**)&fi, &len) || !fi) return L"";
        return std::to_wstring(HIWORD(fi->dwFileVersionMS)) + L"." + std::to_wstring(LOWORD(fi->dwFileVersionMS)) + L"." +
            std::to_wstring(HIWORD(fi->dwFileVersionLS)) + L"." + std::to_wstring(LOWORD(fi->dwFileVersionLS));
    }

    std::vector<std::wstring> LoadedModules()
    {
        std::vector<HMODULE> mods(1024);
        DWORD needed = 0;
        HANDLE self = GetCurrentProcess();
        while (EnumProcessModules(self, mods.data(), (DWORD)(mods.size() * sizeof(HMODULE)), &needed) && needed > mods.size() * sizeof(HMODULE))
            mods.resize(needed / sizeof(HMODULE));
        mods.resize(needed / sizeof(HMODULE));
        std::vector<std::wstring> names;
        for (HMODULE m : mods)
        {
            wchar_t name[MAX_PATH];
            if (GetModuleBaseNameW(self, m, name, MAX_PATH)) names.push_back(name);
        }
        return names;
    }
}
