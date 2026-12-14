// The game's own address list, bin\x64\cyberpunk2077_addresses.json (shipped by CDPR since 2.0, ~1.1 million entries):
// {"Linker map timestamp": "<hex stamp> (...)", "Addresses": [{"hash": "<decimal>", ..., "offset": "<section>:<hex>"}, ...]}.
// The hashes are the ones the RED4ext SDK uses (Detail/AddressHashes.hpp); <section> is 1-based in the exe's PE section table.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace cp
{
    struct AddressTable
    {
        uint32_t stamp = 0;                                  // the linker stamp the file was made for (the exe's PE TimeDateStamp)
        std::vector<std::pair<uint32_t, uint64_t>> entries;  // hash -> (section << 32) | offset, sorted by hash
    };

    // "" or why the file could not be read.
    std::string ParseAddresses(const std::wstring& path, AddressTable& out);

    // Section virtual addresses and the COFF stamp from PE headers (a file's first 4 KB or a loaded image); false if not a PE.
    bool PeInfo(const unsigned char* headers, size_t size, std::vector<uint32_t>& sectionVAs, uint32_t& stamp);

    // The RVA of a hash, 0 when the hash or its section is unknown.
    uint32_t RvaOf(const AddressTable& t, const std::vector<uint32_t>& sections, uint32_t hash);

    // "" or why the module cannot run on this table: a function it needs is neither in it nor replaced by a stand-in.
    std::string CheckNeeded(const AddressTable& t, const std::vector<uint32_t>& sections);

    // Whether Resolve has an answer for a hash (the table, or a stand-in), and whether CheckNeeded asks for it.
    bool Covered(const AddressTable& t, const std::vector<uint32_t>& sections, uint32_t hash);
    bool Needed(uint32_t hash);

    // Makes Resolve use this table for the running exe at base: "" or why not (stamp mismatch, CheckNeeded).
    std::string UseAddresses(AddressTable&& t, uintptr_t base);
}
