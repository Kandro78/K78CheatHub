// KCD.Module.Test.dll only (never packaged): the row table for KcdTests, without starting anything or
// touching a game. Writes into buf and returns the byte count (-1 if it does not fit).
#include "host.h"
#include <cstring>

se::Game KcdMake();

// "id\tkind\ttab\tlabel\targs\n" per row
extern "C" __declspec(dllexport) int __cdecl se_test_rows(char* buf, int n)
{
    std::string out;
    for (auto& r : KcdMake().rows) out += r.id + "\t" + std::to_string(r.kind) + "\t" + r.tab + "\t" + r.label + "\t" + r.argsHint + "\n";
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}

std::vector<std::string>& KcdTestChunks();
void KcdTestGame(int game);

// Every Lua chunk the rows of one game (1 = KCD1, 2 = KCD2) would run, joined by "\n--K78--\n": each toggle on and off,
// each button, each pick-list entry, the first list entry. Nothing runs; KcdTests compiles them with a Lua 5.1.
extern "C" __declspec(dllexport) int __cdecl se_test_lua(int game, char* buf, int n)
{
    KcdTestGame(game);
    auto& chunks = KcdTestChunks();
    chunks.clear();
    for (auto& r : KcdMake().rows)
    {
        try
        {
            size_t verbs = r.verbs.empty() ? 1 : r.verbs.size();
            if (r.kind == se::Toggle) { if (r.run) r.run(1); if (r.off) r.off(); }
            else if (r.kind == se::List) { auto e = r.entries(""); for (size_t v = 0; v < verbs; v++) r.act((double)v, "", e.at(0).key); }
            else if (!r.options.empty()) for (auto& o : r.options) r.act(0, o.substr(o.rfind('=') + 1), "");
            else for (size_t v = 0; v < verbs; v++) r.act((double)v, "n=1;x=1;y=1;name=return 1", "");
        }
        catch (const std::exception& e) { chunks.push_back(std::string("error(") + r.id + "): " + e.what() + " ]] unfinished"); }
    }
    KcdTestGame(0);
    std::string out;
    for (auto& c : chunks) out += c + "\n--K78--\n";
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}

// the hello's Cheats JSON array (SeHost's own serialiser) for one game (1 = KCD1, 2 = KCD2), for tests\CheatTexts.cs
extern "C" __declspec(dllexport) int __cdecl se_test_cheats(int game, char* buf, int n)
{
    KcdTestGame(game);
    auto out = se::CheatsJson(KcdMake());
    KcdTestGame(0);
    if ((int)out.size() >= n) return -1;
    memcpy(buf, out.data(), out.size());
    return (int)out.size();
}
