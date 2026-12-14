#include "addresses.h"
#include "red.h"
#include "host.h"
#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace cp
{
    namespace
    {
        AddressTable table;
        std::vector<uint32_t> sections;
        uintptr_t imageBase = 0;

        namespace Hash = RED4ext::Detail::AddressHashes;
        constexpr uint32_t FRAME = 3592689218; // red::GameAppRunningState::OnTick, as adapter.cpp

        // Every hash the module calls on any row (CyberpunkTests finds them in the built DLL). The script runner is not
        // here: only the five script-hook rows need it (PrepareHooks).
        constexpr struct { uint32_t hash; const char* name; } NEEDED[] = {
            { FRAME, "GameAppRunningState_OnTick" },
            { Hash::CBaseFunction_ExecuteScripted, "CBaseFunction_ExecuteScripted" },
            { Hash::CBaseFunction_ExecuteNative, "CBaseFunction_ExecuteNative" },
            { Hash::CClass_CreateInstance, "CClass_CreateInstance" },
            { Hash::CClass_GetProperty, "CClass_GetProperty" },
            { Hash::CClass_InitializeProperties, "CClass_InitializeProperties" },
            { Hash::CClass_AssignDefaultValuesToProperties, "CClass_AssignDefaultValuesToProperties" },
            { Hash::CGameEngine, "CGameEngine" },
            { Hash::CNamePool_Get, "CNamePool_Get" },
            { Hash::CRTTISystem_Get, "CRTTISystem_Get" },
            { Hash::CStack_vtbl, "CStack_vtbl" },
            { Hash::Handle_ctor, "Handle_ctor" },
            { Hash::Handle_DecWeakRef, "Handle_DecWeakRef" },
            { Hash::TweakDB_Get, "TweakDB_Get" },
        };

        // Patch 2.51 inlined two functions the SDK calls. The stand-ins do what the game's inlined copies do, with the
        // functions those still call (checked in the 2.51 exe: each has over 15,000 callers of exactly this shape).
        constexpr uint32_t REFCNT_FREE = 3174633806;      // void(RefCnt*): frees a handle's counters
        constexpr uint32_t TWEAKDB_INSTANCE = 3180664207; // TweakDB*, null until the first use
        constexpr uint32_t TWEAKDB_CREATE = 2614037038;   // void(): sets it

        void DecWeakRef(RED4ext::SharedPtrBase<void>* p)
        {
            if (!p->refCount || InterlockedDecrement(&p->refCount->weakRefs) != 0) return;
            static auto release = (void (*)(RED4ext::RefCnt*))Resolve(REFCNT_FREE);
            release(p->refCount);
            p->refCount = nullptr;
        }

        RED4ext::TweakDB* GetTweakDB()
        {
            static auto instance = (RED4ext::TweakDB* volatile*)Resolve(TWEAKDB_INSTANCE);
            if (!*instance) ((void (*)())Resolve(TWEAKDB_CREATE))();
            return *instance;
        }

        struct StandIn { uint32_t hash; uintptr_t fn; std::vector<uint32_t> uses; };
        const std::vector<StandIn>& StandIns()
        {
            static const std::vector<StandIn> all{
                { Hash::Handle_DecWeakRef, (uintptr_t)&DecWeakRef, { REFCNT_FREE } },
                { Hash::TweakDB_Get, (uintptr_t)&GetTweakDB, { TWEAKDB_INSTANCE, TWEAKDB_CREATE } },
            };
            return all;
        }

        bool ReadAll(const std::wstring& path, std::string& out)
        {
            HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
            if (f == INVALID_HANDLE_VALUE) return false;
            LARGE_INTEGER size{};
            bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (1LL << 31);
            if (ok)
            {
                out.resize((size_t)size.QuadPart);
                DWORD got = 0;
                ok = ReadFile(f, out.data(), (DWORD)out.size(), &got, nullptr) && got == out.size();
            }
            CloseHandle(f);
            return ok;
        }
    }

    std::string ParseAddresses(const std::wstring& path, AddressTable& out)
    {
        std::string s;
        if (!ReadAll(path, s)) return "cannot read bin\\x64\\cyberpunk2077_addresses.json";
        static const char STAMP[] = "\"Linker map timestamp\": \"", HASH[] = "\"hash\": \"", OFFSET[] = "\"offset\": \"";
        auto p = s.find(STAMP);
        if (p == std::string::npos) return "cyberpunk2077_addresses.json has no linker stamp";
        out.stamp = (uint32_t)strtoul(s.c_str() + p + sizeof STAMP - 1, nullptr, 16);
        out.entries.clear();
        out.entries.reserve(1200000);
        while ((p = s.find(HASH, p)) != std::string::npos)
        {
            p += sizeof HASH - 1;
            uint32_t hash = (uint32_t)strtoul(s.c_str() + p, nullptr, 10);
            auto o = s.find(OFFSET, p);
            auto next = s.find(HASH, p);
            if (o == std::string::npos || (next != std::string::npos && o > next)) continue; // an entry without an offset
            o += sizeof OFFSET - 1;
            char* colon = nullptr;
            uint64_t section = strtoul(s.c_str() + o, &colon, 16);
            if (!colon || *colon != ':') continue;
            uint64_t offset = strtoull(colon + 1, nullptr, 16);
            out.entries.emplace_back(hash, (section << 32) | (offset & 0xFFFFFFFF));
            p = o;
        }
        std::sort(out.entries.begin(), out.entries.end());
        return out.entries.empty() ? "cyberpunk2077_addresses.json lists no addresses" : "";
    }

    bool PeInfo(const unsigned char* h, size_t size, std::vector<uint32_t>& vas, uint32_t& stamp)
    {
        if (size < 0x400 || h[0] != 'M' || h[1] != 'Z') return false;
        auto lfanew = *(const int32_t*)(h + 0x3C);
        if (lfanew <= 0 || (size_t)lfanew + sizeof(IMAGE_NT_HEADERS64) > size) return false;
        auto nt = (const IMAGE_NT_HEADERS64*)(h + lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
        stamp = nt->FileHeader.TimeDateStamp;
        auto sec = IMAGE_FIRST_SECTION(nt);
        if ((const unsigned char*)(sec + nt->FileHeader.NumberOfSections) > h + size) return false;
        vas.clear();
        for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) vas.push_back(sec[i].VirtualAddress);
        return true;
    }

    uint32_t RvaOf(const AddressTable& t, const std::vector<uint32_t>& secs, uint32_t hash)
    {
        auto it = std::lower_bound(t.entries.begin(), t.entries.end(), std::make_pair(hash, (uint64_t)0));
        if (it == t.entries.end() || it->first != hash) return 0;
        uint32_t section = (uint32_t)(it->second >> 32);
        if (section == 0 || section > secs.size()) return 0;
        return secs[section - 1] + (uint32_t)it->second;
    }

    bool Covered(const AddressTable& t, const std::vector<uint32_t>& secs, uint32_t hash)
    {
        if (RvaOf(t, secs, hash)) return true;
        for (auto& s : StandIns())
            if (s.hash == hash) return std::all_of(s.uses.begin(), s.uses.end(), [&](uint32_t u) { return RvaOf(t, secs, u) != 0; });
        return false;
    }

    bool Needed(uint32_t hash)
    {
        return std::any_of(std::begin(NEEDED), std::end(NEEDED), [&](auto& n) { return n.hash == hash; });
    }

    std::string CheckNeeded(const AddressTable& t, const std::vector<uint32_t>& secs)
    {
        std::string names;
        for (auto& n : NEEDED) if (!Covered(t, secs, n.hash)) names += (names.empty() ? "" : ", ") + std::string(n.name);
        return names.empty() ? "" : "this game version is not supported yet, its address file lacks " + names;
    }

    std::string UseAddresses(AddressTable&& t, uintptr_t base)
    {
        std::vector<uint32_t> secs;
        uint32_t stamp = 0;
        if (!PeInfo((const unsigned char*)base, 0x1000, secs, stamp)) return "the exe's PE headers could not be read";
        if (stamp != t.stamp)
        {
            char m[160];
            sprintf_s(m, "cyberpunk2077_addresses.json (stamp %08X) does not match Cyberpunk2077.exe (stamp %08X)", t.stamp, stamp);
            return m;
        }
        auto why = CheckNeeded(t, secs);
        if (!why.empty()) return why;
        table = std::move(t);
        sections = std::move(secs);
        imageBase = base;
        return "";
    }

    uintptr_t Resolve(uint32_t hash)
    {
        uint32_t rva = imageBase ? RvaOf(table, sections, hash) : 0;
        if (rva) return imageBase + rva;
        for (auto& s : StandIns()) if (s.hash == hash) return s.fn; // its own parts were checked in UseAddresses
        se::Log("no address for hash " + std::to_string(hash));
        return 0;
    }
}
