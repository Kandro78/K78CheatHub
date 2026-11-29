#include "addresses.h"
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
        table = std::move(t);
        sections = std::move(secs);
        imageBase = base;
        return "";
    }

    uintptr_t Resolve(uint32_t hash)
    {
        uint32_t rva = imageBase ? RvaOf(table, sections, hash) : 0;
        if (!rva) { se::Log("no address for hash " + std::to_string(hash)); return 0; }
        return imageBase + rva;
    }
}
