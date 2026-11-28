// App-supplied list keys for the CommonLib modules (Skyrim, Enderal): form ids in hex, decimal parts, "a|b|c" keys.
// Bad input throws se::InputError (reported, the row stays usable), never a plain exception (that breaks the row).
// Include after the mod's PCH (RE types) and host.h.
#pragma once

namespace Keys
{
    inline std::string Hex(RE::FormID id) { return std::format("{:08X}", id); }
    inline RE::FormID ParseId(const std::string& s)
    {
        std::size_t used = 0;
        unsigned long v = 0;
        try { v = std::stoul(s, &used, 16); } catch (...) { used = 0; }
        if (s.empty() || used != s.size()) throw se::InputError("pick an entry first");
        return static_cast<RE::FormID>(v);
    }
    // A decimal number from an app-supplied key; anything else is bad input, not a broken row.
    inline unsigned long Num(const std::string& s)
    {
        std::size_t used = 0;
        unsigned long v = 0;
        try { v = std::stoul(s, &used); } catch (...) { used = 0; }
        if (s.empty() || used != s.size()) throw se::InputError("pick an entry first");
        return v;
    }
    template <class T> T* Form(const std::string& key)
    {
        auto f = RE::TESForm::LookupByID<T>(ParseId(key));
        if (!f) throw se::InputError("that entry is gone");
        return f;
    }
    inline std::vector<std::string> Split(const std::string& s)
    {
        std::vector<std::string> out;
        std::stringstream ss(s);
        for (std::string p; std::getline(ss, p, '|');) out.push_back(p);
        return out;
    }
    inline std::string Need(const std::string& key) { if (key.empty()) throw se::InputError("pick an entry first"); return key; }
}
