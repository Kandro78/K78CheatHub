// OR.Module: The Elder Scrolls IV: Oblivion Remastered rows on SeHost, injected into the vanilla game; no UE4SS or mod needed.
// Writes run through UKismetSystemLibrary::ExecuteConsoleCommand ("ObvConsole <cmd>") and UAltarCheatManager::SendMultipleOblivionCommand
// via UObject::ProcessEvent. Synchronous reads use the game's read-only console entry (0x6555280) with ConsoleVPrint (0x6633400)
// output capture, plus UVActorValuesPairingComponent::GetFloatBaseActorValue for instant attribute and skill reads.
// Verified on OblivionRemastered-Win64-Shipping.exe 1.512.105.0 (PE stamp 0xF19077A4, SizeOfImage 0x09E1E000):
//   UEngine::Tick rva 0x31C4D60 (main-thread frame hook)
//   UObject::ProcessEvent rva 0x10F3EA0
//   FNamePool rva 0x906C780 (Blocks at +0x10; 2-byte entry header, bit 0 wide, len = header >> 6)
//   GUObjectArray.ObjObjects rva 0x9112A70 (chunk table, 0x10000 items of 0x18 bytes per chunk)
//   VOblivionUEPairingGateIsInitialized rva 0x92CE740
//   ExecConsoleRead rva 0x6555280 (read-only commands only; callee frees heap buffer via FMemory::Free, paired with 0x0D989D0)
//   ConsoleVPrint rva 0x6633400
#include "host.h"
#include "tables.inl"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

std::string ORDecodeName(const unsigned char* e)
{
    uint16_t h = *(const uint16_t*)e;
    int len = h >> 6;
    std::string s;
    s.reserve((size_t)len);
    for (int i = 0; i < len; i++) s += (char)((h & 1) ? e[2 + i * 2] : e[2 + i]);
    return s;
}

namespace
{
    struct Site { uint32_t rva; unsigned char bytes[16]; };
    constexpr Site ENGINE_TICK{ 0x31C4D60, { 0x44, 0x88, 0x44, 0x24, 0x18, 0x53, 0x57, 0x41, 0x54, 0x41, 0x56, 0x48, 0x81, 0xEC, 0xD8, 0x00 } };
    constexpr Site PROCESS_EVENT{ 0x10F3EA0, { 0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x10 } };
    constexpr Site EXEC_CONSOLE{ 0x6555280, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x81, 0xEC, 0xD0, 0x00 } };
    constexpr Site CONSOLE_VPRINT{ 0x6633400, { 0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 } };
    constexpr uint32_t GAME_ALLOC_RVA = 0x0D989D0;
    constexpr unsigned char GAME_ALLOC_BYTES[5] = { 0x33, 0xD2, 0xE9, 0x69, 0xA5 };
    constexpr uint32_t NAME_POOL = 0x906C780, OBJECTS = 0x9112A70, PAIRING_INIT_FLAG = 0x92CE740;

    BYTE* Base() { return (BYTE*)GetModuleHandleW(nullptr); }

    std::string Identity(BYTE* base)
    {
        auto dos = (const IMAGE_DOS_HEADER*)base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return "not a valid PE image";
        auto nt = (const IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
        if (nt->FileHeader.TimeDateStamp != 0xF19077A4 || nt->OptionalHeader.SizeOfImage != 0x09E1E000)
            return "this is not the Oblivion Remastered build the hub knows (1.512.105.0, PE stamp F19077A4)";
        if (memcmp(base + ENGINE_TICK.rva, ENGINE_TICK.bytes, sizeof ENGINE_TICK.bytes) != 0)
            return "UEngine::Tick holds unexpected bytes";
        if (memcmp(base + PROCESS_EVENT.rva, PROCESS_EVENT.bytes, sizeof PROCESS_EVENT.bytes) != 0)
            return "UObject::ProcessEvent holds unexpected bytes";
        if (memcmp(base + EXEC_CONSOLE.rva, EXEC_CONSOLE.bytes, sizeof EXEC_CONSOLE.bytes) != 0)
            return "ExecConsole holds unexpected bytes";
        if (memcmp(base + CONSOLE_VPRINT.rva, CONSOLE_VPRINT.bytes, sizeof CONSOLE_VPRINT.bytes) != 0)
            return "ConsoleVPrint holds unexpected bytes";
        if (memcmp(base + GAME_ALLOC_RVA, GAME_ALLOC_BYTES, sizeof GAME_ALLOC_BYTES) != 0)
            return "FMemory allocator thunk holds unexpected bytes";
        return "";
    }

    // ------------------------------------------------------------------------- UE5 reflection --
    struct FName { uint32_t index; int32_t number; };
    struct UObject { void** vtable; uint32_t flags; int32_t index; UObject* cls; FName name; UObject* outer; };
    struct ObjItem { UObject* object; int32_t flags, cluster, serial, pad; };
    struct ObjectArray { ObjItem** chunks; ObjItem* preallocated; int32_t max, num, maxChunks, numChunks; };
    static_assert(sizeof(ObjItem) == 0x18 && sizeof(UObject) == 0x28);
    constexpr uint32_t RF_ClassDefaultObject = 0x10;

    struct FString { const wchar_t* data; int32_t num, max; };
    struct FArray { void* data; int32_t num, max; };

    using ProcessEventFn = void(__fastcall*)(UObject*, UObject*, void*);
    using GameAllocFn = void*(__fastcall*)(size_t);
    struct GameStdString { union { char buf[16]; char* ptr; }; size_t size; size_t cap; };
    static_assert(sizeof(GameStdString) == 0x20);
    using ExecConsoleFn = void(__fastcall*)(void*, void*, GameStdString*);
    using ConsoleVPrintFn = void(__fastcall*)(void*, const char*, va_list);

    ProcessEventFn g_processEvent = nullptr;
    GameAllocFn g_gameAlloc = nullptr;
    ExecConsoleFn g_execConsole = nullptr;
    ConsoleVPrintFn g_origVPrint = nullptr;

    std::string Lower(std::string s)
    {
        for (char& c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    }

    std::string Utf8(const wchar_t* w, int n)
    {
        if (!w || n <= 0) return "";
        int sz = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
        if (sz <= 0) return "";
        std::string s((size_t)sz, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w, n, s.data(), sz, nullptr, nullptr);
        return s;
    }

    std::wstring WideUtf8(const std::string& s)
    {
        if (s.empty()) return L"";
        int sz = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
        if (sz <= 0) return std::wstring(s.begin(), s.end());
        std::wstring w((size_t)sz, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), sz);
        return w;
    }

    std::string Text(FName n)
    {
        BYTE* block = *(BYTE**)(Base() + NAME_POOL + 0x10 + (size_t)(n.index >> 16) * 8);
        if (!block) return "";
        return ORDecodeName(block + (size_t)(n.index & 0xFFFF) * 2);
    }

    std::string Name(const UObject* o)
    {
        if (!o) return "";
        return o->name.number ? Text(o->name) + "_" + std::to_string(o->name.number - 1) : Text(o->name);
    }

    UObject* Super(UObject* cls) { return cls ? *(UObject**)((BYTE*)cls + 0x40) : nullptr; }

    bool IsA(const UObject* o, const UObject* cls)
    {
        if (!o || !cls) return false;
        for (UObject* c = o->cls; c; c = Super(c)) if (c == cls) return true;
        return false;
    }

    bool Alive(const UObject* o)
    {
        if (!o || o->index < 0) return false;
        auto* a = (ObjectArray*)(Base() + OBJECTS);
        if (!a->chunks || o->index >= a->num) return false;
        BYTE* chunk = (BYTE*)a->chunks[o->index / 0x10000];
        return chunk && ((ObjItem*)chunk)[o->index % 0x10000].object == o;
    }

    template <class F> void EachObject(F f)
    {
        auto* a = (ObjectArray*)(Base() + OBJECTS);
        if (!a->chunks) return;
        int n = a->num;
        for (int i = 0; i < n; i++)
        {
            ObjItem* chunk = a->chunks[i / 0x10000];
            if (!chunk) continue;
            if (UObject* o = chunk[i % 0x10000].object)
                if (f(o)) return;
        }
    }

    UObject* TryClass(const std::string& name)
    {
        static std::unordered_map<std::string, UObject*> cache;
        if (auto it = cache.find(name); it != cache.end() && Alive(it->second)) return it->second;
        UObject* found = nullptr;
        EachObject([&](UObject* o) {
            if (!o->cls || Name(o) != name) return false;
            std::string kind = Name(o->cls);
            if (kind.find("Class") == std::string::npos) return false;
            found = o;
            return true;
        });
        if (found) cache[name] = found;
        return found;
    }

    UObject* Class(const std::string& name)
    {
        if (UObject* c = TryClass(name)) return c;
        throw std::runtime_error("missing UE class " + name);
    }

    UObject* Function(UObject* cls, const std::string& name)
    {
        static std::map<std::pair<UObject*, std::string>, UObject*> cache;
        auto key = std::make_pair(cls, name);
        if (auto it = cache.find(key); it != cache.end() && Alive(it->second)) return it->second;
        UObject* found = nullptr;
        for (UObject* c = cls; c && !found; c = Super(c))
            EachObject([&](UObject* o) {
                if (o->outer != c || !o->cls || Name(o) != name) return false;
                if (Name(o->cls).find("Function") == std::string::npos) return false;
                found = o;
                return true;
            });
        if (!found) throw std::runtime_error(Name(cls) + " has no function " + name);
        return cache[key] = found;
    }

    UObject* Cdo(UObject* cls)
    {
        static std::unordered_map<UObject*, UObject*> cache;
        if (auto it = cache.find(cls); it != cache.end() && Alive(it->second)) return it->second;
        UObject* found = nullptr;
        EachObject([&](UObject* o) {
            if (o->cls != cls || !(o->flags & RF_ClassDefaultObject)) return false;
            found = o;
            return true;
        });
        if (!found) throw std::runtime_error(Name(cls) + " has no CDO");
        return cache[cls] = found;
    }

    UObject* LiveInstance(UObject* cls)
    {
        if (!cls) return nullptr;
        struct Kept { UObject* obj; int32_t idx; ULONGLONG at; };
        static std::unordered_map<UObject*, Kept> kept;
        Kept& k = kept[cls];
        if (k.obj && Alive(k.obj) && k.obj->index == k.idx && IsA(k.obj, cls) && !(k.obj->flags & RF_ClassDefaultObject))
            return k.obj;
        ULONGLONG now = GetTickCount64();
        if (k.at && now - k.at < 250) return nullptr;
        UObject* inst = nullptr;
        EachObject([&](UObject* o) {
            if (!o->cls || (o->flags & RF_ClassDefaultObject) || !IsA(o, cls)) return false;
            inst = o; // take the newest live instance if multiple exist
            return false;
        });
        k = { inst, inst ? inst->index : -1, now };
        return inst;
    }

    std::vector<UObject*> AllLive(UObject* cls)
    {
        std::vector<UObject*> out;
        if (!cls) return out;
        EachObject([&](UObject* o) {
            if (o->cls && !(o->flags & RF_ClassDefaultObject) && IsA(o, cls)) out.push_back(o);
            return false;
        });
        return out;
    }

    int32_t PropOffset(UObject* cls, const char* propName)
    {
        static std::map<std::pair<UObject*, std::string>, int32_t> cache;
        auto key = std::make_pair(cls, std::string(propName));
        if (auto it = cache.find(key); it != cache.end()) return it->second;
        for (UObject* c = cls; c; c = Super(c))
            for (BYTE* f = *(BYTE**)((BYTE*)c + 0x50); f; f = *(BYTE**)(f + 0x18))
                if (_stricmp(Text(*(FName*)(f + 0x20)).c_str(), propName) == 0)
                    return cache[key] = *(int32_t*)(f + 0x44);
        throw std::runtime_error(Name(cls) + " has no property " + propName);
    }

    struct ParamMeta { std::vector<int32_t> argOffsets; uint16_t parmsSize; uint16_t retOffset; };

    const ParamMeta& GetParamMeta(UObject* fn)
    {
        static std::unordered_map<UObject*, ParamMeta> cache;
        if (auto it = cache.find(fn); it != cache.end()) return it->second;
        ParamMeta m{};
        m.parmsSize = *(uint16_t*)((BYTE*)fn + 0xB6);
        m.retOffset = *(uint16_t*)((BYTE*)fn + 0xB8);
        for (BYTE* f = *(BYTE**)((BYTE*)fn + 0x50); f; f = *(BYTE**)(f + 0x18))
        {
            int32_t off = *(int32_t*)(f + 0x44);
            if (m.retOffset != 0xFFFF && off == (int32_t)m.retOffset) continue;
            if (_stricmp(Text(*(FName*)(f + 0x20)).c_str(), "ReturnValue") == 0) continue;
            m.argOffsets.push_back(off);
        }
        return cache[fn] = std::move(m);
    }

    struct Params
    {
        UObject* fn;
        const ParamMeta& meta;
        std::vector<BYTE> mem;
        explicit Params(UObject* f) : fn(f), meta(GetParamMeta(f)), mem((size_t)meta.parmsSize + 0x40, 0) {}
        size_t argCount() const { return meta.argOffsets.size(); }
        template <class T> T& arg(size_t idx)
        {
            if (idx >= meta.argOffsets.size()) throw std::runtime_error(Name(fn) + " missing param " + std::to_string(idx));
            return *(T*)(mem.data() + meta.argOffsets[idx]);
        }
        template <class T> T ret() const
        {
            if (meta.retOffset == 0xFFFF) throw std::runtime_error(Name(fn) + " has no return value");
            return *(const T*)(mem.data() + meta.retOffset);
        }
        void call(UObject* self) { g_processEvent(self, fn, mem.data()); }
    };

    // ------------------------------------------------------------- console reads and writes --
    volatile DWORD g_captureTid = 0;
    std::string g_captureBuf;

    void __fastcall ConsoleVPrintDetour(void* self, const char* fmt, va_list va)
    {
        DWORD tid = g_captureTid;
        if (tid && GetCurrentThreadId() == tid && fmt)
        {
            if (g_captureBuf.size() < 65536)
            {
                char buf[2048];
                va_list copy;
                va_copy(copy, va);
                int n = _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, copy);
                va_end(copy);
                if (n > 0) g_captureBuf.append(buf, (size_t)n);
                else if (n < 0) g_captureBuf.append(buf);
                g_captureBuf.push_back('\n');
            }
            return;
        }
        if (g_origVPrint) g_origVPrint(self, fmt, va);
    }

    bool PairingReady() { return *(const uint8_t*)(Base() + PAIRING_INIT_FLAG) != 0; }

    bool IsAllowedReadCmd(const std::string& cmd)
    {
        static const char* const kPrefixes[] = {
            "player.get", "getpc", "getgs ", "show ", "getquestrunning ", "getstage ", "getstagedone "
        };
        for (const char* p : kPrefixes)
            if (_strnicmp(cmd.c_str(), p, strlen(p)) == 0) return true;
        return false;
    }

    // Runs a read-only Oblivion console command synchronously on the game thread.
    // Never pass state-changing commands here: 0x6555280 with null context faults on writes.
    std::string ReadConsole(const std::string& cmd)
    {
        if (!PairingReady() || !g_execConsole || !g_gameAlloc) return "";
        if (!IsAllowedReadCmd(cmd)) throw std::runtime_error("blocked non-read console command: " + cmd);
        GameStdString gs{};
        if (cmd.size() < 16)
        {
            memcpy(gs.buf, cmd.c_str(), cmd.size() + 1);
            gs.size = cmd.size();
            gs.cap = 15;
        }
        else
        {
            size_t cap = (cmd.size() | 0xFu);
            if (cap >= 0xFE0u) throw se::InputError("console command too long");
            char* heap = (char*)g_gameAlloc(cap + 1);
            if (!heap) return "";
            memcpy(heap, cmd.c_str(), cmd.size() + 1);
            gs.ptr = heap;
            gs.size = cmd.size();
            gs.cap = cap;
        }
        g_captureBuf.clear();
        g_captureTid = GetCurrentThreadId();
        g_execConsole(nullptr, nullptr, &gs);
        g_captureTid = 0;
        return g_captureBuf;
    }

    std::optional<double> ParseTrailingNumber(const std::string& s)
    {
        int e = (int)s.size() - 1;
        while (e >= 0 && std::isspace((unsigned char)s[e])) e--;
        if (e < 0) return std::nullopt;
        int b = e;
        while (b >= 0 && (std::isdigit((unsigned char)s[b]) || s[b] == '.' || s[b] == '-')) b--;
        b++;
        if (b > e) return std::nullopt;
        std::string tok = s.substr((size_t)b, (size_t)(e - b + 1));
        char* endp = nullptr;
        double v = std::strtod(tok.c_str(), &endp);
        if (!endp || *endp != '\0' || !std::isfinite(v)) return std::nullopt;
        return v;
    }

    std::optional<double> ReadNumber(const std::string& cmd)
    {
        for (int attempt = 0; attempt < 2; attempt++)
        {
            std::string out = ReadConsole(cmd);
            if (auto v = ParseTrailingNumber(out)) return v;
            if (out.empty()) return std::nullopt;
        }
        return std::nullopt;
    }

    UObject* Controller()
    {
        UObject* cls = TryClass("BP_AltarPlayerController_C");
        if (!cls) cls = TryClass("VOblivionPlayerController");
        return cls ? LiveInstance(cls) : nullptr;
    }

    UObject* Pawn(UObject* pc = nullptr)
    {
        if (!pc) pc = Controller();
        if (!pc) return nullptr;
        Params p(Function(Class("Controller"), "K2_GetPawn"));
        p.call(pc);
        UObject* pawn = p.ret<UObject*>();
        return Alive(pawn) ? pawn : nullptr;
    }

    UObject* CheatManager(UObject* pc = nullptr)
    {
        if (!pc) pc = Controller();
        if (!pc) return nullptr;
        UObject* cm = *(UObject**)((BYTE*)pc + PropOffset(Class("PlayerController"), "CheatManager"));
        return Alive(cm) ? cm : nullptr;
    }

    bool ExecUE(const std::string& cmd)
    {
        UObject* pc = Controller();
        if (!pc) return false;
        UObject* ksl = Class("KismetSystemLibrary");
        std::wstring w = WideUtf8(cmd);
        Params p(Function(ksl, "ExecuteConsoleCommand"));
        p.arg<UObject*>(0) = pc;
        p.arg<FString>(1) = { w.c_str(), (int32_t)w.size() + 1, (int32_t)w.size() + 1 };
        if (p.argCount() >= 3) p.arg<UObject*>(2) = pc;
        if (p.argCount() >= 4) p.arg<bool>(3) = false;
        p.call(Cdo(ksl));
        return true;
    }

    bool RunObv(const std::string& cmd) { return ExecUE("ObvConsole " + cmd); }

    bool RunMany(const std::vector<std::string>& cmds)
    {
        if (cmds.empty()) return true;
        if (UObject* cm = CheatManager())
        {
            UObject* fn = nullptr;
            try { fn = Function(cm->cls, "SendMultipleOblivionCommand"); } catch (...) {}
            if (fn)
            {
                std::vector<std::wstring> ws;
                ws.reserve(cmds.size());
                std::vector<FString> fs;
                fs.reserve(cmds.size());
                for (const auto& c : cmds)
                {
                    ws.push_back(WideUtf8(c));
                    const auto& w = ws.back();
                    fs.push_back({ w.c_str(), (int32_t)w.size() + 1, (int32_t)w.size() + 1 });
                }
                Params p(fn);
                p.arg<FArray>(0) = { fs.data(), (int32_t)fs.size(), (int32_t)fs.size() };
                p.call(cm);
                return true;
            }
        }
        for (const auto& c : cmds) RunObv(c);
        return true;
    }

    // ------------------------------------------------------------------ state and load hooks --
    using NativeExecFn = void(__fastcall*)(UObject*, void*, void*);
    NativeExecFn g_origFadeEnd = nullptr, g_origFadeBegin = nullptr, g_origGoMainMenu = nullptr;
    bool g_fadeHooksInstalled = false;
    bool g_fading = false;
    bool g_onMainMenu = false;
    bool g_fadeEndSeen = false;
    ULONGLONG g_readySince = 0;

    void __fastcall HookFadeToGameEnd(UObject* ctx, void* stack, void* res)
    {
        g_fading = false;
        g_onMainMenu = false;
        g_fadeEndSeen = true;
        if (g_origFadeEnd) g_origFadeEnd(ctx, stack, res);
    }

    void __fastcall HookFadeToBlackBegin(UObject* ctx, void* stack, void* res)
    {
        g_fading = true;
        g_readySince = 0;
        if (g_origFadeBegin) g_origFadeBegin(ctx, stack, res);
    }

    void __fastcall HookGoToMainMenu(UObject* ctx, void* stack, void* res)
    {
        g_fading = true;
        g_onMainMenu = true;
        g_fadeEndSeen = false;
        g_readySince = 0;
        if (g_origGoMainMenu) g_origGoMainMenu(ctx, stack, res);
    }

    void EnsureFadeHooks()
    {
        if (g_fadeHooksInstalled) return;
        UObject* lcd = TryClass("VLevelChangeData");
        if (!lcd) return;
        auto hookExec = [&](const char* fnName, NativeExecFn detour, NativeExecFn& orig) {
            try
            {
                UObject* fn = Function(lcd, fnName);
                auto slot = (NativeExecFn*)((BYTE*)fn + 0xD8);
                if (*slot && *slot != detour) { orig = *slot; *slot = detour; }
            }
            catch (...) {}
        };
        hookExec("OnFadeToGameEndEventReceived", &HookFadeToGameEnd, g_origFadeEnd);
        hookExec("OnFadeToBlackBeginEventReceived", &HookFadeToBlackBegin, g_origFadeBegin);
        hookExec("GoToMainMenuAfterFadeToBlack", &HookGoToMainMenu, g_origGoMainMenu);
        g_fadeHooksInstalled = true;
    }

    bool AnyActiveWidget(const char* clsName)
    {
        UObject* cls = TryClass(clsName);
        if (!cls) return false;
        UObject* caw = TryClass("CommonActivatableWidget");
        if (!caw) return false;
        UObject* fn = nullptr;
        try { fn = Function(caw, "IsActivated"); } catch (...) { return false; }
        for (UObject* w : AllLive(cls))
        {
            Params p(fn);
            p.call(w);
            if (p.ret<bool>()) return true;
        }
        return false;
    }

    std::string OuterChainNames(UObject* o)
    {
        std::string s;
        for (UObject* cur = o; cur; cur = cur->outer)
        {
            if (!s.empty()) s += '.';
            s += Name(cur);
        }
        return s;
    }

    std::string CurrentLevelName()
    {
        UObject* pc = Controller();
        UObject* gs = TryClass("GameplayStatics");
        if (!pc || !gs) return "";
        Params p(Function(gs, "GetCurrentLevelName"));
        p.arg<UObject*>(0) = pc;
        if (p.argCount() >= 2) p.arg<bool>(1) = true;
        p.call(Cdo(gs));
        FString s = p.ret<FString>();
        return s.num > 1 ? Utf8(s.data, s.num - 1) : "";
    }

    bool RawReady()
    {
        if (!PairingReady()) return false;
        EnsureFadeHooks();
        if (g_fading || g_onMainMenu) return false;
        UObject* pc = Controller();
        if (!pc) return false;
        UObject* pawn = Pawn(pc);
        if (!pawn) return false;
        UObject* avComp = nullptr;
        try { avComp = *(UObject**)((BYTE*)pawn + PropOffset(pawn->cls, "ActorValuesPairingComponent")); } catch (...) {}
        if (!Alive(avComp)) return false;

        std::string chain = OuterChainNames(pc);
        if (chain.find("L_SeamlessTransition") != std::string::npos) return false;
        if (AnyActiveWidget("VLegacyMainMenu") || AnyActiveWidget("VLoadingScreen") || AnyActiveWidget("VLegacyLoadingMenu"))
            return false;

        if (chain.find("L_PersistentDungeon") != std::string::npos && !g_fadeEndSeen)
        {
            // Main menu runs in L_PersistentDungeon with a live VMainMenuViewModel whose background levels are loaded.
            if (UObject* mmCls = TryClass("VMainMenuViewModel"))
                if (LiveInstance(mmCls) != nullptr) return false;
        }
        return true;
    }

    bool Ready()
    {
        if (!RawReady()) { g_readySince = 0; return false; }
        ULONGLONG now = GetTickCount64();
        if (!g_readySince) g_readySince = now;
        return now - g_readySince >= 1500;
    }

    std::string State()
    {
        g_captureTid = 0; // recover if an SEH fault unwound out of ReadConsole
        static ULONGLONG lastCheck = 0;
        static bool cachedReady = false;
        ULONGLONG now = GetTickCount64();
        if (!lastCheck || now - lastCheck >= 200)
        {
            lastCheck = now;
            cachedReady = Ready();
        }
        return cachedReady ? "Running" : "Main menu or loading";
    }

    // --------------------------------------------------------- plugin load order & mod items --
    struct RuntimeItem
    {
        uint16_t plugin; // 1-based into g_plugins
        uint32_t localId;
        bool isAmmo;
        std::string name;
    };

    bool g_dataLoaded = false;
    std::vector<std::string> g_plugins;
    std::map<uint16_t, int> g_pluginGuess;   // 1-based plugin -> load index from Plugins.txt
    std::map<std::string, int> g_pluginOrder; // lowercase filename -> load index from Plugins.txt
    std::map<uint16_t, int> g_resolvedPlugin; // 1-based plugin -> verified console load index (-1 if not loaded)
    std::vector<RuntimeItem> g_items;

    std::wstring DataDirW()
    {
        wchar_t exePath[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring p(exePath);
        size_t s = p.find_last_of(L"\\/");
        if (s == std::wstring::npos) return L"";
        return p.substr(0, s + 1) + L"..\\..\\Content\\Dev\\ObvData\\Data\\";
    }

    bool ReadBinaryFile(const std::wstring& path, std::string& out)
    {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        f.seekg(0, std::ios::end);
        auto sz = f.tellg();
        if (sz <= 0 || sz > 64 * 1024 * 1024) return false;
        out.resize((size_t)sz);
        f.seekg(0, std::ios::beg);
        f.read(out.data(), sz);
        return (bool)f;
    }

    uint16_t U16(const std::string& b, size_t o) { uint16_t v = 0; if (o + 2 <= b.size()) memcpy(&v, b.data() + o, 2); return v; }
    uint32_t U32(const std::string& b, size_t o) { uint32_t v = 0; if (o + 4 <= b.size()) memcpy(&v, b.data() + o, 4); return v; }

    std::string ZStrCp1252ToUtf8(const std::string& s)
    {
        size_t n = 0;
        while (n < s.size() && s[n] != '\0') n++;
        if (n == 0) return "";
        int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)n, nullptr, 0);
        if (wlen > 0)
        {
            std::string clean(s.data(), n);
            for (char& c : clean) if (c == '\t' || c == '\r' || c == '\n') c = ' ';
            return clean;
        }
        wlen = MultiByteToWideChar(1252, 0, s.data(), (int)n, nullptr, 0);
        if (wlen <= 0) return "";
        std::wstring w((size_t)wlen, L'\0');
        MultiByteToWideChar(1252, 0, s.data(), (int)n, w.data(), wlen);
        std::string u = Utf8(w.data(), wlen);
        for (char& c : u) if (c == '\t' || c == '\r' || c == '\n') c = ' ';
        return u;
    }

    bool IsModItemType(const char* t4)
    {
        static const char* const kTypes[] = {
            "WEAP", "ARMO", "CLOT", "MISC", "BOOK", "INGR", "ALCH", "AMMO", "KEYM", "SGST", "SLGM", "APPA", "LIGH"
        };
        for (const char* k : kTypes) if (memcmp(t4, k, 4) == 0) return true;
        return false;
    }

    struct ModParsedItem
    {
        uint32_t localId;
        std::string type4;
        std::string name;
        std::string owner;
        bool gone;
    };

    void WalkPluginRecords(const std::string& b, size_t p, size_t stop, bool top, const std::vector<std::string>& masters, std::vector<ModParsedItem>& out)
    {
        while (p + 20 <= stop && stop <= b.size())
        {
            const char* t = b.data() + p;
            if (memcmp(t, "GRUP", 4) == 0)
            {
                uint32_t sz = U32(b, p + 4);
                if (sz < 20 || p + sz > stop) return;
                if (!top || IsModItemType(b.data() + p + 8)) WalkPluginRecords(b, p + 20, p + sz, false, masters, out);
                p += sz;
            }
            else
            {
                uint32_t sz = U32(b, p + 4), flags = U32(b, p + 8), fid = U32(b, p + 12);
                size_t body = p + 20;
                if (body + sz > stop) return;
                p = body + sz;
                uint32_t mi = fid >> 24;
                if (IsModItemType(t) && (flags & 0x40000u) == 0 && mi <= masters.size())
                {
                    std::string t4(t, 4);
                    std::string owner = mi < masters.size() ? masters[mi] : "";
                    std::string full, edid, bmdt, data;
                    uint32_t big = 0;
                    for (size_t i = body; i + 6 <= body + sz;)
                    {
                        std::string st(b.data() + i, 4);
                        uint32_t sn = U16(b, i + 4);
                        i += 6;
                        if (st == "XXXX") { big = U32(b, i); i += sn; continue; }
                        if (big) { sn = big; big = 0; }
                        if (i + sn > body + sz) break;
                        if (st == "FULL" && full.empty()) full.assign(b.data() + i, sn);
                        else if (st == "EDID" && edid.empty()) edid.assign(b.data() + i, sn);
                        else if (st == "BMDT" && bmdt.empty()) bmdt.assign(b.data() + i, sn);
                        else if (st == "DATA" && data.empty()) data.assign(b.data() + i, sn);
                        i += sn;
                    }
                    std::string name = ZStrCp1252ToUtf8(full);
                    std::string edidL = Lower(ZStrCp1252ToUtf8(edid));
                    bool playable = !((t4 == "ARMO" || t4 == "CLOT") && (U32(bmdt, 0) & 0x400000u) != 0);
                    bool carryable = t4 != "LIGH" || (data.size() >= 32 && (U32(data, 12) & 2u) != 0);
                    if (!owner.empty())
                        out.push_back({ fid & 0xFFFFFFu, t4, name, owner, (flags & 0x20u) != 0 || !playable || !carryable });
                    else if (!name.empty() && playable && carryable && edidL.rfind("test", 0) != 0)
                        out.push_back({ fid & 0xFFFFFFu, t4, name, "", false });
                }
            }
        }
    }

    std::vector<ModParsedItem> ReadModPlugin(const std::string& b)
    {
        std::vector<ModParsedItem> out;
        if (b.size() < 20 || memcmp(b.data(), "TES4", 4) != 0) return out;
        uint32_t hsize = U32(b, 4);
        if (20 + (size_t)hsize > b.size()) return out;
        std::vector<std::string> masters;
        for (size_t i = 20; i + 6 <= 20 + (size_t)hsize;)
        {
            std::string st(b.data() + i, 4);
            uint16_t sn = U16(b, i + 4);
            i += 6;
            if (i + sn > 20 + (size_t)hsize) break;
            if (st == "MAST") masters.push_back(ZStrCp1252ToUtf8(b.substr(i, sn)));
            i += sn;
        }
        WalkPluginRecords(b, 20 + (size_t)hsize, b.size(), true, masters, out);
        return out;
    }

    void LoadRuntimeData()
    {
        if (g_dataLoaded) return;
        g_dataLoaded = true;
        g_plugins.assign(std::begin(kBasePlugins), std::end(kBasePlugins));
        g_items.reserve(std::size(kBaseItems) + 256);
        std::unordered_map<std::string, size_t> byForm;
        std::set<std::string> baseSet;
        for (const char* p : kBasePlugins) baseSet.insert(Lower(p));
        for (const auto& it : kBaseItems)
        {
            size_t idx = g_items.size();
            g_items.push_back({ it.plugin, it.localId, it.isAmmo, it.name });
            byForm[Lower(g_plugins[it.plugin - 1]) + ":" + std::to_string(it.localId)] = idx;
        }

        std::wstring dataDir = DataDirW();
        std::string pluginsTxt;
        if (dataDir.empty() || !ReadBinaryFile(dataDir + L"Plugins.txt", pluginsTxt)) return;

        std::vector<std::string> active;
        size_t pos = 0;
        while (pos < pluginsTxt.size())
        {
            size_t e = pluginsTxt.find_first_of("\r\n", pos);
            std::string line = se::Trim(pluginsTxt.substr(pos, e == std::string::npos ? std::string::npos : e - pos));
            pos = e == std::string::npos ? pluginsTxt.size() : pluginsTxt.find_first_not_of("\r\n", e);
            if (line.empty() || line[0] == '#') continue;
            std::string low = Lower(line);
            bool seen = false;
            for (const auto& a : active) if (Lower(a) == low) { seen = true; break; }
            if (!seen) active.push_back(line);
        }
        for (size_t i = 0; i < active.size(); i++) g_pluginOrder[Lower(active[i])] = (int)i;

        bool addedOrChanged = false;
        std::vector<bool> gone(g_items.size(), false);
        for (size_t idx = 0; idx < active.size(); idx++)
        {
            const std::string& pname = active[idx];
            if (baseSet.count(Lower(pname))) continue;
            std::string raw;
            if (!ReadBinaryFile(dataDir + WideUtf8(pname), raw)) continue;
            uint16_t pi = 0;
            for (const auto& mp : ReadModPlugin(raw))
            {
                if (!mp.owner.empty())
                {
                    auto it = byForm.find(Lower(mp.owner) + ":" + std::to_string(mp.localId));
                    if (it != byForm.end())
                    {
                        if (mp.gone) { if (it->second < gone.size()) gone[it->second] = true; addedOrChanged = true; }
                        else if (!mp.name.empty()) { g_items[it->second].name = mp.name; addedOrChanged = true; }
                    }
                }
                else
                {
                    if (!pi)
                    {
                        g_plugins.push_back(pname);
                        pi = (uint16_t)g_plugins.size();
                        g_pluginGuess[pi] = (int)idx;
                    }
                    size_t nidx = g_items.size();
                    g_items.push_back({ pi, mp.localId, mp.type4 == "AMMO", mp.name });
                    gone.push_back(false);
                    byForm[Lower(pname) + ":" + std::to_string(mp.localId)] = nidx;
                    addedOrChanged = true;
                }
            }
        }
        if (addedOrChanged)
        {
            std::vector<RuntimeItem> kept;
            kept.reserve(g_items.size());
            for (size_t i = 0; i < g_items.size(); i++) if (!gone[i]) kept.push_back(std::move(g_items[i]));
            std::sort(kept.begin(), kept.end(), [](const RuntimeItem& a, const RuntimeItem& b) {
                return Lower(a.name) < Lower(b.name);
            });
            g_items = std::move(kept);
        }
    }

    bool ValidForm(const std::string& hex)
    {
        std::string out = ReadConsole("player.getitemcount " + hex);
        return !out.empty() && out.find("SysWindowCompileAndRun") == std::string::npos;
    }

    std::string HexForm(int loadIdx, uint32_t localId)
    {
        char buf[16];
        sprintf_s(buf, "%02X%06X", loadIdx & 0xFF, localId & 0xFFFFFFu);
        return buf;
    }

    int ResolvePlugin(uint16_t pi)
    {
        LoadRuntimeData();
        if (pi == 0 || pi > g_plugins.size()) return -1;
        if (auto it = g_resolvedPlugin.find(pi); it != g_resolvedPlugin.end()) return it->second;

        std::vector<uint32_t> probes;
        for (const auto& it : g_items)
            if (it.plugin == pi) { probes.push_back(it.localId); if (probes.size() == 2) break; }

        g_resolvedPlugin[pi] = -1;
        if (probes.empty())
        {
            if (auto ord = g_pluginOrder.find(Lower(g_plugins[pi - 1])); ord != g_pluginOrder.end())
                return g_resolvedPlugin[pi] = ord->second;
            bool same = true;
            for (uint16_t p = 1; p <= kBasePluginCount; p++)
            {
                if (p != pi && !g_resolvedPlugin.count(p)) ResolvePlugin(p);
                if (g_resolvedPlugin.count(p) && g_resolvedPlugin[p] >= 0 && g_resolvedPlugin[p] != (int)p - 1) same = false;
            }
            return g_resolvedPlugin[pi] = same ? (int)pi - 1 : -1;
        }

        int first = g_pluginGuess.count(pi) ? g_pluginGuess[pi] : (int)pi - 1;
        int from = 0;
        std::vector<int> order = { first };
        if (g_pluginGuess.count(pi))
        {
            for (uint16_t p = 1; p <= kBasePluginCount; p++)
            {
                int bi = ResolvePlugin(p);
                if (bi >= 0 && bi + 1 > from) from = bi + 1;
            }
            if (first < from) order.clear();
        }
        int hi = g_pluginGuess.count(pi) ? 0xFE : 0x30;
        for (int i = from; i <= hi; i++) if (i != first) order.push_back(i);
        for (int idx : order)
        {
            bool all = true;
            for (uint32_t lid : probes)
                if (!ValidForm(HexForm(idx, lid))) { all = false; break; }
            if (all) return g_resolvedPlugin[pi] = idx;
        }
        return -1;
    }

    std::string FormHex(uint16_t pi, uint32_t localId)
    {
        int idx = ResolvePlugin(pi);
        return idx >= 0 ? HexForm(idx, localId) : "";
    }

    std::string FormHex(FormRef f) { return FormHex(f.plugin, f.localId); }

    std::string FormKey(uint16_t pi, uint32_t localId)
    {
        LoadRuntimeData();
        if (pi > kBasePluginCount && pi <= g_plugins.size()) return g_plugins[pi - 1] + ":" + std::to_string(localId);
        return std::to_string(pi) + ":" + std::to_string(localId);
    }

    std::string Thousands(long long n)
    {
        bool neg = n < 0;
        unsigned long long u = neg ? (unsigned long long)(-n) : (unsigned long long)n;
        std::string s = std::to_string(u), out;
        for (size_t i = 0; i < s.size(); i++)
        {
            if (i > 0 && (s.size() - i) % 3 == 0) out += ',';
            out += s[i];
        }
        return neg ? "-" + out : out;
    }

    // ------------------------------------------------------------------------- cheat state --
    std::unordered_map<std::string, double> g_gmstNormal;
    std::optional<float> g_fallNormal;
    bool g_noFall = false;
    float g_fallFactor = 1.0f;
    int g_fallChoice = 1;

    // Separate wanted vs applied state so switching cheats off or disconnecting during a door load / transition
    // flushes game-side undo once Running resumes instead of dropping the undo or flipping switches back on.
    bool g_carryWanted = false, g_carryApplied = false;
    UObject* g_carryPawn = nullptr;
    bool g_lockbreakWanted = false, g_lockbreakApplied = false;
    bool g_wearWanted = false, g_wearApplied = false;

    int g_jumpChoice = 1, g_jumpApplied = 1;
    int g_moveChoice = 1, g_moveApplied = 1;
    int g_weaponChoice = 1, g_weaponApplied = 1;
    int g_weatherChoice = 1;
    int g_sizeChoice = 3, g_sizeApplied = 3;
    int g_todChoice = 1;
    bool g_sizeReadOnce = false;

    std::map<std::string, bool> g_consoleWanted = { { "tcl", false }, { "tdt", false }, { "tai", false }, { "tcai", false } };
    std::map<std::string, bool> g_consoleApplied = { { "tcl", false }, { "tdt", false }, { "tai", false }, { "tcai", false } };
    bool g_godWanted = false, g_godApplied = false;

    bool g_magickaOn = false;
    bool g_arrowsOn = false;
    bool g_freezeTimeWanted = false, g_freezeTimeApplied = false;
    double g_savedTimescale = 30.0;
    bool g_weatherLockWanted = false, g_weatherLockApplied = false;
    std::string g_weatherLockHex;
    bool g_hideGrassWanted = false, g_hideGrassApplied = false;
    bool g_hideHudWanted = false, g_hideHudApplied = false;

    bool g_wasRunning = false;
    bool g_flushAfterRun = false;
    ULONGLONG g_refreshValuesAt = 0;
    ULONGLONG g_lastMagickaAt = 0, g_lastArrowAt = 0, g_lastWeatherAt = 0;
    std::string g_equippedArrowHex;
    size_t g_arrowScanIdx = 0;

    struct SavedSpot { bool valid = false; double x = 0, y = 0; std::string level; } g_spot;

    std::optional<double> GmstBase(const char* name)
    {
        if (auto it = g_gmstNormal.find(name); it != g_gmstNormal.end()) return it->second;
        auto v = ReadNumber(std::string("getgs ") + name);
        if (v) g_gmstNormal[name] = *v;
        return v;
    }

    void ScaleGmst(const std::vector<const char*>& names, double factor)
    {
        std::vector<std::string> cmds;
        for (const char* n : names)
        {
            auto base = GmstBase(n);
            if (!base) continue;
            double b = *base == 0.0 ? 1.0 : *base;
            double val = factor == 1.0 ? *base : b * factor;
            char line[96];
            sprintf_s(line, "setgs %s %.4f", n, val == 0.0 ? 0.0 : val);
            cmds.push_back(line);
        }
        RunMany(cmds);
    }

    void SyncFallDamage()
    {
        UObject* cls = TryClass("VOblivionInitialSettings");
        if (!cls) return;
        UObject* cdo = nullptr;
        try { cdo = Cdo(cls); } catch (...) { return; }
        int32_t off = 0;
        try { off = PropOffset(cls, "FallDamageBase"); } catch (...) { return; }
        auto* slot = (float*)((BYTE*)cdo + off);
        if (!g_fallNormal) g_fallNormal = *slot;
        float mult = g_noFall ? 0.0f : g_fallFactor;
        *slot = *g_fallNormal * mult;
    }

    void SyncCarry(bool on)
    {
        ScaleGmst({ "fActorStrengthEncumbranceMult" }, on ? 1000.0 : 1.0);
        auto base = GmstBase("fActorStrengthEncumbranceMult");
        UObject* pawn = Pawn();
        if (base && pawn)
        {
            try
            {
                auto* slot = (float*)((BYTE*)pawn + PropOffset(pawn->cls, "StrengthEncumbranceMult"));
                *slot = (float)(on ? (*base * 1000.0) : *base);
                RunMany({ "player.modav encumbrance 1", "player.modav encumbrance -1" });
            }
            catch (...) {}
        }
        g_carryPawn = on ? pawn : nullptr;
    }

    bool IsGodModeOn()
    {
        UObject* cm = CheatManager();
        if (!cm) return false;
        Params p(Function(cm->cls, "IsInGodMode"));
        p.call(cm);
        return p.ret<bool>();
    }

    void SetGodMode(bool on)
    {
        if (!CheatManager()) return;
        if (IsGodModeOn() != on) RunObv("tgm");
    }

    void SetHudVisible(bool visible)
    {
        UObject* cls = TryClass("VUIStateSubsystem");
        UObject* ss = cls ? LiveInstance(cls) : nullptr;
        if (!ss) return;
        Params p(Function(cls, "SetGlobalVisibility"));
        p.arg<bool>(0) = visible;
        p.call(ss);
    }

    std::optional<double> ReadActorValue(int avIndex)
    {
        UObject* pawn = Pawn();
        if (!pawn) return std::nullopt;
        UObject* comp = *(UObject**)((BYTE*)pawn + PropOffset(pawn->cls, "ActorValuesPairingComponent"));
        if (!Alive(comp)) return std::nullopt;
        Params p(Function(comp->cls, "GetFloatBaseActorValue"));
        p.arg<uint8_t>(0) = (uint8_t)avIndex;
        p.call(comp);
        return std::round((double)p.ret<float>());
    }

    void SetActorValue(const char* avName, double v)
    {
        char buf[64];
        sprintf_s(buf, "player.setav %s %d", avName, (int)std::floor(v));
        RunObv(buf);
    }

    bool AddItemForm(FormRef f, int qty)
    {
        std::string hex = FormHex(f);
        if (hex.empty()) return false;
        char buf[64];
        sprintf_s(buf, "player.additem %s %d", hex.c_str(), qty);
        return RunObv(buf);
    }

    std::string EquippedArrowHex()
    {
        if (!g_equippedArrowHex.empty())
        {
            if (ReadNumber("player.getequipped " + g_equippedArrowHex).value_or(0.0) > 0.0)
                return g_equippedArrowHex;
            g_equippedArrowHex.clear();
        }
        LoadRuntimeData();
        std::vector<size_t> ammoIndices;
        for (size_t i = 0; i < g_items.size(); i++) if (g_items[i].isAmmo) ammoIndices.push_back(i);
        if (ammoIndices.empty()) return "";
        size_t checks = std::min<size_t>(8, ammoIndices.size());
        for (size_t k = 0; k < checks; k++)
        {
            const auto& it = g_items[ammoIndices[g_arrowScanIdx % ammoIndices.size()]];
            g_arrowScanIdx = (g_arrowScanIdx + 1) % ammoIndices.size();
            std::string hex = FormHex(it.plugin, it.localId);
            if (!hex.empty() && ReadNumber("player.getequipped " + hex).value_or(0.0) > 0.0)
            {
                g_equippedArrowHex = hex;
                return hex;
            }
        }
        return "";
    }

    void ScheduleValueRefresh() { g_refreshValuesAt = GetTickCount64() + 200; }

    void FlushPendingUndo()
    {
        if (g_godApplied && !g_godWanted) { SetGodMode(false); g_godApplied = false; }
        for (auto& [k, app] : g_consoleApplied)
            if (app && !g_consoleWanted[k]) { RunObv(k); app = false; }
        if (g_carryApplied && !g_carryWanted) { SyncCarry(false); g_carryApplied = false; }
        if (g_lockbreakApplied && !g_lockbreakWanted) { ScaleGmst({ "fLockPickBreakBase", "fLockPickBreakMult" }, 1.0); g_lockbreakApplied = false; }
        if (g_wearApplied && !g_wearWanted)
        {
            ScaleGmst({ "fDamageWeaponConditionBase", "fDamageWeaponConditionMult", "fDamageToArmorPercentage", "fDamageToWeaponPercentage" }, 1.0);
            g_wearApplied = false;
        }
        if (g_jumpApplied != 1 && g_jumpChoice == 1) { ScaleGmst({ "fJumpHeightMin", "fJumpHeightMax" }, 1.0); g_jumpApplied = 1; }
        if (g_moveApplied != 1 && g_moveChoice == 1) { ScaleGmst({ "fMoveCharWalkMin", "fMoveCharWalkMax" }, 1.0); g_moveApplied = 1; }
        if (g_weaponApplied != 1 && g_weaponChoice == 1) { ScaleGmst({ "fDamageWeaponMult" }, 1.0); g_weaponApplied = 1; }
        if (g_sizeApplied != 3 && g_sizeChoice == 3) { RunObv("player.setscale 1.00"); g_sizeApplied = 3; }
        if (g_freezeTimeApplied && !g_freezeTimeWanted)
        {
            RunObv("set timescale to " + std::to_string((int)std::floor(g_savedTimescale)));
            g_freezeTimeApplied = false;
        }
        if (g_weatherLockApplied && !g_weatherLockWanted) { RunObv("releaseweatheroverride"); g_weatherLockApplied = false; }
        if (g_hideGrassApplied && !g_hideGrassWanted) { ExecUE("grass.DensityScale 1"); ExecUE("foliage.DensityScale 1"); g_hideGrassApplied = false; }
        if (g_hideHudApplied && !g_hideHudWanted) { SetHudVisible(true); g_hideHudApplied = false; }
    }

    void UpkeepTick(const std::string& state)
    {
        g_captureTid = 0;
        if (state != "Running")
        {
            g_wasRunning = false;
            g_flushAfterRun = false;
            if (g_onMainMenu)
            {
                g_godApplied = false;
                for (auto& kv : g_consoleApplied) kv.second = false;
                g_carryPawn = nullptr;
            }
            return;
        }
        // Frame 1 of Running lets SeHost::Tick re-arm still-active toggles after SwitchOffApplied; Frame 2 flushes genuine undos.
        if (!g_wasRunning) { g_wasRunning = true; g_flushAfterRun = true; }
        else if (g_flushAfterRun) { g_flushAfterRun = false; FlushPendingUndo(); }

        ULONGLONG now = GetTickCount64();
        if (g_refreshValuesAt && now >= g_refreshValuesAt)
        {
            g_refreshValuesAt = 0;
            se::RefreshValues();
        }
        if (g_magickaOn && now - g_lastMagickaAt >= 500)
        {
            g_lastMagickaAt = now;
            RunObv("player.restoreav magicka 100000");
        }
        if (g_arrowsOn && now - g_lastArrowAt >= 1000)
        {
            g_lastArrowAt = now;
            std::string hex = EquippedArrowHex();
            if (!hex.empty())
            {
                auto cnt = ReadNumber("player.getitemcount " + hex);
                if (cnt && *cnt < 20.0)
                {
                    char cmd[64];
                    sprintf_s(cmd, "player.additem %s %d", hex.c_str(), 50 - (int)*cnt);
                    RunObv(cmd);
                }
            }
        }
        if (g_weatherLockWanted && now - g_lastWeatherAt >= 15000)
        {
            g_lastWeatherAt = now;
            if (!g_weatherLockHex.empty()) RunObv("forceweather " + g_weatherLockHex);
        }
    }

#ifdef HUB_PROBE
    void ProbeTick(const std::string& state)
    {
        static ULONGLONG bootAt = GetTickCount64();
        static bool clickedContinue = false;
        static ULONGLONG lastMsgCheck = 0;
        ULONGLONG now = GetTickCount64();
        if (!PairingReady()) return;

        if (!clickedContinue && state != "Running" && now - bootAt >= 10000)
        {
            if (UObject* cls = TryClass("VMainMenuViewModel"))
                if (UObject* vm = LiveInstance(cls))
                {
                    Params p(Function(cls, "RegisterSendClickedContinue"));
                    p.call(vm);
                    clickedContinue = true;
                    se::Log("probe: clicked Continue on VMainMenuViewModel");
                }
        }
        if (clickedContinue && now - lastMsgCheck >= 1500)
        {
            lastMsgCheck = now;
            if (UObject* cls = TryClass("VMessageMenuViewModel"))
                for (UObject* vm : AllLive(cls))
                {
                    Params pm(Function(cls, "GetMessage"));
                    pm.call(vm);
                    Params ktl(Function(Class("KismetTextLibrary"), "Conv_TextToString"));
                    memcpy(&ktl.arg<BYTE>(0), pm.mem.data() + pm.meta.retOffset, 0x10);
                    ktl.call(Cdo(Class("KismetTextLibrary")));
                    FString s = ktl.ret<FString>();
                    if (s.num > 1)
                    {
                        Params click(Function(cls, "RegisterSendClickedButton"));
                        click.arg<int32_t>(0) = 0;
                        click.call(vm);
                        se::Log("probe: dismissed VMessageMenuViewModel button 0");
                    }
                }
        }
    }
#endif

    // ----------------------------------------------------------------------- row builders --
    se::Row ConsoleSwitch(const char* id, const char* tab, const char* label, const char* desc, const char* cmd)
    {
        std::string key(cmd);
        return se::Row{
            .id = id, .label = label, .tab = tab, .desc = desc, .kind = se::Toggle,
            .run = [key](double) {
                g_consoleWanted[key] = true;
                if (!g_consoleApplied[key]) { RunObv(key); g_consoleApplied[key] = true; }
            },
            .off = [key] {
                g_consoleWanted[key] = false;
                if (Ready() && g_consoleApplied[key]) { RunObv(key); g_consoleApplied[key] = false; }
                else if (g_onMainMenu) g_consoleApplied[key] = false;
            },
            .read = [key]() -> std::optional<double> { return g_consoleWanted[key] ? 1.0 : 0.0; }
        };
    }

    struct AttrDef { const char* label; const char* av; int idx; };
    constexpr AttrDef kAttributes[] = {
        { "Strength", "strength", 0 }, { "Intelligence", "intelligence", 1 }, { "Willpower", "willpower", 2 },
        { "Agility", "agility", 3 }, { "Speed", "speed", 4 }, { "Endurance", "endurance", 5 },
        { "Personality", "personality", 6 }, { "Luck", "luck", 7 }
    };
    constexpr AttrDef kSkills[] = {
        { "Acrobatics", "acrobatics", 26 }, { "Alchemy", "alchemy", 19 }, { "Alteration", "alteration", 20 },
        { "Armorer", "armorer", 12 }, { "Athletics", "athletics", 13 }, { "Blade", "blade", 14 },
        { "Block", "block", 15 }, { "Blunt", "blunt", 16 }, { "Conjuration", "conjuration", 21 },
        { "Destruction", "destruction", 22 }, { "Hand-to-Hand", "handtohand", 17 }, { "Heavy Armor", "heavyarmor", 18 },
        { "Illusion", "illusion", 23 }, { "Light Armor", "lightarmor", 27 }, { "Marksman", "marksman", 28 },
        { "Mercantile", "mercantile", 29 }, { "Mysticism", "mysticism", 24 }, { "Restoration", "restoration", 25 },
        { "Security", "security", 30 }, { "Sneak", "sneak", 31 }, { "Speechcraft", "speechcraft", 32 }
    };
    constexpr const char* kSchools[] = { "Alteration", "Conjuration", "Destruction", "Illusion", "Mysticism", "Restoration" };
    constexpr const char* kWeatherNames[] = { "Clear", "Cloudy", "Overcast", "Fog", "Rain", "Thunderstorm", "Snow" };

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> r;
        r.reserve(90);

        // ---- Player (42) ----
        r.push_back(se::Row{
            .id = "Player/God mode", .label = "God mode", .tab = "Player",
            .desc = "No damage, unlimited magicka, fatigue and carry weight.", .kind = se::Toggle,
            .run = [](double) { g_godWanted = true; SetGodMode(true); g_godApplied = true; },
            .off = [] {
                g_godWanted = false;
                if (Ready() && g_godApplied) { SetGodMode(false); g_godApplied = false; }
                else if (g_onMainMenu) g_godApplied = false;
            },
            .read = []() -> std::optional<double> {
                if (g_godApplied && !g_godWanted) return 0.0;
                return (g_godWanted || IsGodModeOn()) ? 1.0 : 0.0;
            }
        });

        r.push_back(se::Row{
            .id = "Player/No fall damage", .label = "No fall damage", .tab = "Player",
            .desc = "Falls from any height do no damage.", .kind = se::Toggle,
            .run = [](double) { if (!g_noFall) { g_noFall = true; SyncFallDamage(); } },
            .off = [] { g_noFall = false; SyncFallDamage(); },
            .read = []() -> std::optional<double> { return g_noFall ? 1.0 : 0.0; }
        });

        static constexpr float kFallFactors[] = { 1.0f, 0.75f, 0.5f, 0.25f, 0.1f };
        r.push_back(se::Row{
            .id = "Player/Fall damage", .label = "Fall damage", .tab = "Player",
            .desc = "How much damage falls do (roughly; No fall damage overrides it).",
            .kind = se::Number, .min = 1, .max = 5,
            .options = { "Normal=1", "75%=2", "50%=3", "25%=4", "10%=5" }, .def = 1,
            .run = [](double v) {
                int i = std::clamp((int)std::lround(v), 1, 5);
                g_fallChoice = i; g_fallFactor = kFallFactors[i - 1]; SyncFallDamage();
            },
            .off = [] { g_fallChoice = 1; g_fallFactor = 1.0f; SyncFallDamage(); },
            .read = []() -> std::optional<double> { return (double)g_fallChoice; }
        });

        r.push_back(se::Row{
            .id = "Player/Unlimited carry weight", .label = "Unlimited carry weight", .tab = "Player",
            .desc = "Carry any weight without being over-encumbered.", .kind = se::Toggle,
            .run = [](double) {
                g_carryWanted = true;
                UObject* p = Pawn();
                if (!g_carryApplied || p != g_carryPawn) { g_carryApplied = true; SyncCarry(true); }
            },
            .off = [] {
                g_carryWanted = false;
                if (Ready() && g_carryApplied) { SyncCarry(false); g_carryApplied = false; }
                g_carryPawn = nullptr;
            },
            .read = []() -> std::optional<double> { return g_carryWanted ? 1.0 : 0.0; }
        });

        r.push_back(se::Row{
            .id = "Player/Restore health, magicka and fatigue", .label = "Restore health, magicka and fatigue", .tab = "Player",
            .desc = "Fills all three bars.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                RunMany({ "player.restoreav health 100000", "player.restoreav magicka 100000", "player.restoreav fatigue 100000" });
                return std::string("Restored");
            }
        });

        r.push_back(se::Row{
            .id = "Player/Cure diseases", .label = "Cure diseases", .tab = "Player",
            .desc = "Removes every disease.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                std::vector<std::string> cmds;
                for (const auto& d : kDiseases)
                {
                    std::string hex = FormHex(d);
                    if (!hex.empty()) cmds.push_back("player.removespell " + hex);
                }
                RunMany(cmds);
                return std::string("Diseases cured");
            }
        });

        r.push_back(se::Row{
            .id = "Player/Level", .label = "Level", .tab = "Player",
            .desc = "Your character level. Type a value or use Left/Right.", .kind = se::Number, .min = 1, .max = 255,
            .run = [](double v) { RunObv("player.setlevel " + std::to_string(std::clamp((int)std::floor(v), 1, 255))); },
            .read = [] { return ReadNumber("player.getlevel"); }
        });

        r.push_back(se::Row{
            .id = "Player/Fame", .label = "Fame", .tab = "Player",
            .desc = "Your fame.", .kind = se::Number, .min = 0, .max = 999,
            .run = [](double v) { RunObv("setpcfame " + std::to_string(std::clamp((int)std::floor(v), 0, 999))); },
            .read = [] { return ReadNumber("getpcfame"); }
        });

        r.push_back(se::Row{
            .id = "Player/Infamy", .label = "Infamy", .tab = "Player",
            .desc = "Your infamy.", .kind = se::Number, .min = 0, .max = 999,
            .run = [](double v) { RunObv("setpcinfamy " + std::to_string(std::clamp((int)std::floor(v), 0, 999))); },
            .read = [] { return ReadNumber("getpcinfamy"); }
        });

        for (const auto& a : kAttributes)
        {
            std::string label = a.label, av = a.av;
            int idx = a.idx;
            r.push_back(se::Row{
                .id = "Player/" + label, .label = label, .tab = "Player",
                .desc = "Base value of " + label + ".", .kind = se::Number, .min = 1, .max = 255,
                .run = [av](double v) { SetActorValue(av.c_str(), std::clamp(v, 1.0, 255.0)); },
                .read = [idx] { return ReadActorValue(idx); }
            });
        }

        r.push_back(se::Row{
            .id = "Player/All skills to 100", .label = "All skills to 100", .tab = "Player",
            .desc = "Raises every skill to 100.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                std::vector<std::string> cmds;
                for (const auto& s : kSkills) cmds.push_back(std::string("player.setav ") + s.av + " 100");
                RunMany(cmds);
                ScheduleValueRefresh();
                return std::string("All skills set to 100");
            }
        });

        for (const auto& s : kSkills)
        {
            std::string label = s.label, av = s.av;
            int idx = s.idx;
            r.push_back(se::Row{
                .id = "Player/" + label, .label = label, .tab = "Player",
                .desc = "Base value of " + label + ".", .kind = se::Number, .min = 0, .max = 100,
                .run = [av](double v) { SetActorValue(av.c_str(), std::clamp(v, 0.0, 100.0)); },
                .read = [idx] { return ReadActorValue(idx); }
            });
        }

        r.push_back(ConsoleSwitch("Player/No clipping (experiment)", "Player", "No clipping (experiment)",
            "Walk and fly through walls and the ground.", "tcl"));

        static constexpr double kJumpFactors[] = { 1.0, 1.5, 2.0, 3.0, 5.0, 10.0 };
        r.push_back(se::Row{
            .id = "Player/Jump height", .label = "Jump height", .tab = "Player",
            .desc = "How high you jump.", .kind = se::Number, .min = 1, .max = 6,
            .options = { "Normal=1", "1.50x=2", "2x=3", "3x=4", "5x=5", "10x=6" }, .def = 1,
            .run = [](double v) {
                int i = std::clamp((int)std::lround(v), 1, 6);
                g_jumpChoice = i; g_jumpApplied = i; ScaleGmst({ "fJumpHeightMin", "fJumpHeightMax" }, kJumpFactors[i - 1]);
            },
            .off = [] {
                g_jumpChoice = 1;
                if (Ready() && g_jumpApplied != 1) { ScaleGmst({ "fJumpHeightMin", "fJumpHeightMax" }, 1.0); g_jumpApplied = 1; }
            },
            .read = []() -> std::optional<double> { return (double)g_jumpChoice; }
        });

        static constexpr double kMoveFactors[] = { 1.0, 1.25, 1.5, 2.0, 3.0 };
        r.push_back(se::Row{
            .id = "Player/Movement speed", .label = "Movement speed", .tab = "Player",
            .desc = "How fast you walk and run.", .kind = se::Number, .min = 1, .max = 5,
            .options = { "Normal=1", "1.25x=2", "1.50x=3", "2x=4", "3x=5" }, .def = 1,
            .run = [](double v) {
                int i = std::clamp((int)std::lround(v), 1, 5);
                g_moveChoice = i; g_moveApplied = i; ScaleGmst({ "fMoveCharWalkMin", "fMoveCharWalkMax" }, kMoveFactors[i - 1]);
            },
            .off = [] {
                g_moveChoice = 1;
                if (Ready() && g_moveApplied != 1) { ScaleGmst({ "fMoveCharWalkMin", "fMoveCharWalkMax" }, 1.0); g_moveApplied = 1; }
            },
            .read = []() -> std::optional<double> { return (double)g_moveChoice; }
        });

        // ---- Combat (4) ----
        static constexpr double kWeaponFactors[] = { 1.0, 2.0, 5.0, 10.0, 100.0 };
        r.push_back(se::Row{
            .id = "Combat/Weapon damage (experiment)", .label = "Weapon damage (experiment)", .tab = "Combat",
            .desc = "Multiplies weapon damage for everyone, enemies too. Use it with god mode.",
            .kind = se::Number, .min = 1, .max = 5,
            .options = { "Normal=1", "2x=2", "5x=3", "10x=4", "100x=5" }, .def = 1,
            .run = [](double v) {
                int i = std::clamp((int)std::lround(v), 1, 5);
                g_weaponChoice = i; g_weaponApplied = i; ScaleGmst({ "fDamageWeaponMult" }, kWeaponFactors[i - 1]);
            },
            .off = [] {
                g_weaponChoice = 1;
                if (Ready() && g_weaponApplied != 1) { ScaleGmst({ "fDamageWeaponMult" }, 1.0); g_weaponApplied = 1; }
            },
            .read = []() -> std::optional<double> { return (double)g_weaponChoice; }
        });

        r.push_back(se::Row{
            .id = "Combat/No weapon and armor wear (experiment)", .label = "No weapon and armor wear (experiment)", .tab = "Combat",
            .desc = "Weapons and armor keep their condition.", .kind = se::Toggle,
            .run = [](double) {
                g_wearWanted = true;
                if (!g_wearApplied)
                {
                    g_wearApplied = true;
                    ScaleGmst({ "fDamageWeaponConditionBase", "fDamageWeaponConditionMult", "fDamageToArmorPercentage", "fDamageToWeaponPercentage" }, 0.0);
                }
            },
            .off = [] {
                g_wearWanted = false;
                if (Ready() && g_wearApplied)
                {
                    ScaleGmst({ "fDamageWeaponConditionBase", "fDamageWeaponConditionMult", "fDamageToArmorPercentage", "fDamageToWeaponPercentage" }, 1.0);
                    g_wearApplied = false;
                }
            },
            .read = []() -> std::optional<double> { return g_wearWanted ? 1.0 : 0.0; }
        });

        r.push_back(ConsoleSwitch("Combat/Enemies ignore you (experiment)", "Combat", "Enemies ignore you (experiment)",
            "Nobody detects you (the game's AI detection is off).", "tdt"));
        r.push_back(ConsoleSwitch("Combat/Freeze AI (experiment)", "Combat", "Freeze AI (experiment)",
            "Every character stands still.", "tai"));

        // ---- Items (7) ----
        r.push_back(se::Row{
            .id = "Items/Add gold", .label = "Add gold", .tab = "Items",
            .desc = "Left/Right picks the amount, Enter adds it.", .kind = se::Action,
            .options = { "100=100", "1,000=1000", "10,000=10000", "100,000=100000" },
            .act = [](double, const std::string& args, const std::string&) {
                std::string s = se::Trim(args);
                long long n = s.empty() ? 100 : std::strtoll(s.c_str(), nullptr, 10);
                if (n != 100 && n != 1000 && n != 10000 && n != 100000)
                    throw se::InputError("amount must be one of 100, 1000, 10000, 100000");
                RunObv("player.additem 0000000F " + std::to_string(n));
                return "Added " + Thousands(n) + " gold";
            }
        });

        r.push_back(se::Row{
            .id = "Items/Add 50 lockpicks", .label = "Add 50 lockpicks", .tab = "Items", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                if (!AddItemForm(kQuickLockpick, 50)) throw se::InputError("Lockpick could not be resolved.");
                return std::string("Added 50 lockpicks");
            }
        });

        r.push_back(se::Row{
            .id = "Items/Add 20 repair hammers", .label = "Add 20 repair hammers", .tab = "Items", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                if (!AddItemForm(kQuickRepairHammer, 20)) throw se::InputError("Repair hammer could not be resolved.");
                return std::string("Added 20 repair hammers");
            }
        });

        r.push_back(se::Row{
            .id = "Items/Add 100 iron arrows", .label = "Add 100 iron arrows", .tab = "Items", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                if (!AddItemForm(kQuickIronArrow, 100)) throw se::InputError("Iron arrow could not be resolved.");
                return std::string("Added 100 iron arrows");
            }
        });

        r.push_back(se::Row{
            .id = "Items/Add a potion pack", .label = "Add a potion pack", .tab = "Items",
            .desc = "10 strong potions each of healing, magicka and fatigue.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                int added = 0;
                if (AddItemForm(kQuickPotionHealth, 10)) added++;
                if (AddItemForm(kQuickPotionMagicka, 10)) added++;
                if (AddItemForm(kQuickPotionFatigue, 10)) added++;
                if (added == 0) throw se::InputError("Potions could not be resolved.");
                return std::string("Added the potion pack");
            }
        });

        r.push_back(se::Row{
            .id = "Items/Add 10 grand soul gems", .label = "Add 10 grand soul gems", .tab = "Items",
            .desc = "Filled with grand souls.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                if (!AddItemForm(kQuickGrandSoulGem, 10)) throw se::InputError("Grand soul gem could not be resolved.");
                return std::string("Added 10 grand soul gems");
            }
        });

        r.push_back(se::Row{
            .id = "Items/Browse all items", .label = "Browse all items", .tab = "Items",
            .desc = "Search every item in the game and add it.", .kind = se::List,
            .verbs = { "Give 1", "Give 10", "Give 100" },
            .act = [](double verb, const std::string&, const std::string& key) {
                if (key.empty()) throw se::InputError("pick an entry first");
                static constexpr int kQty[] = { 1, 10, 100 };
                int v = std::clamp((int)std::lround(verb), 0, 2);
                int qty = kQty[v];
                LoadRuntimeData();
                for (const auto& it : g_items)
                {
                    if (FormKey(it.plugin, it.localId) == key)
                    {
                        std::string hex = FormHex(it.plugin, it.localId);
                        if (hex.empty()) throw se::InputError("This item's plugin is not loaded.");
                        RunObv("player.additem " + hex + " " + std::to_string(qty));
                        return "Added " + Thousands(qty) + " x " + it.name;
                    }
                }
                throw se::InputError("no entry " + key);
            },
            .entries = [](const std::string&) {
                LoadRuntimeData();
                std::vector<se::Entry> out;
                out.reserve(g_items.size());
                for (const auto& it : g_items)
                    if (ResolvePlugin(it.plugin) >= 0)
                        out.push_back({ FormKey(it.plugin, it.localId), it.name });
                return out;
            }
        });

        // ---- Magic (7) ----
        r.push_back(se::Row{
            .id = "Magic/Learn all spells", .label = "Learn all spells", .tab = "Magic",
            .desc = "Teaches every spell in the game.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                std::vector<std::string> cmds;
                for (const auto& sp : kSpells)
                {
                    std::string hex = FormHex(sp.plugin, sp.localId);
                    if (!hex.empty()) cmds.push_back("player.addspell " + hex);
                }
                RunMany(cmds);
                return "Learned " + std::to_string(cmds.size()) + " spells";
            }
        });

        for (uint8_t school = 0; school < 6; school++)
        {
            std::string sname = kSchools[school];
            r.push_back(se::Row{
                .id = "Magic/" + sname, .label = sname, .tab = "Magic",
                .desc = "Spells of the " + sname + " school.", .kind = se::List,
                .verbs = { "Learn" },
                .act = [school](double, const std::string&, const std::string& key) {
                    if (key.empty()) throw se::InputError("pick an entry first");
                    for (const auto& sp : kSpells)
                    {
                        if (sp.school == school && FormKey(sp.plugin, sp.localId) == key)
                        {
                            std::string hex = FormHex(sp.plugin, sp.localId);
                            if (hex.empty()) throw se::InputError("This spell's plugin is not loaded.");
                            RunObv("player.addspell " + hex);
                            return std::string("Learned ") + sp.name;
                        }
                    }
                    throw se::InputError("no entry " + key);
                },
                .entries = [school](const std::string&) {
                    std::vector<se::Entry> out;
                    for (const auto& sp : kSpells)
                        if (sp.school == school && ResolvePlugin(sp.plugin) >= 0)
                            out.push_back({ FormKey(sp.plugin, sp.localId), sp.name });
                    return out;
                }
            });
        }

        // ---- World (10) ----
        r.push_back(se::Row{
            .id = "World/Teleport", .label = "Teleport", .tab = "World",
            .desc = "Travel to any place or interior.", .kind = se::List,
            .verbs = { "Travel" },
            .act = [](double, const std::string&, const std::string& key) {
                if (key.size() < 2 || key[0] != '#') throw se::InputError("pick an entry first");
                size_t idx = se::Index(key.substr(1), std::size(kMarkers) + std::size(kCells) + 1);
                if (idx == 0) throw se::InputError("pick an entry first");
                size_t z = idx - 1;
                if (z < std::size(kMarkers))
                {
                    const auto& m = kMarkers[z];
                    char cmd[64];
                    sprintf_s(cmd, "coe %d %d", (int)m.cellX, (int)m.cellY);
                    RunObv(cmd);
                    return std::string("Travelling to ") + m.travel;
                }
                const auto& c = kCells[z - std::size(kMarkers)];
                RunObv(std::string("coc ") + c.edid);
                return std::string("Travelling to ") + c.label;
            },
            .entries = [](const std::string&) {
                std::vector<se::Entry> out;
                out.reserve(std::size(kMarkers) + std::size(kCells));
                size_t n = 1;
                for (const auto& m : kMarkers) out.push_back({ "#" + std::to_string(n++), m.label });
                for (const auto& c : kCells) out.push_back({ "#" + std::to_string(n++), c.label });
                return out;
            }
        });

        auto moveToQuestTarget = [](double, const std::string&, const std::string&) {
            RunObv("movetoquesttarget");
            return std::string("Moved to the quest target");
        };

        r.push_back(se::Row{
            .id = "World/Move to the quest target", .label = "Move to the quest target", .tab = "World",
            .desc = "Takes you to the target of your active quest.", .kind = se::Action, .act = moveToQuestTarget
        });

        se::AddSavedPositions(r, "World/Save current position", "World/Saved positions", "World", L"OR.positions.txt",
            []() -> se::Spot {
                std::string lvl = CurrentLevelName();
                if (lvl.empty()) throw se::InputError("load a save first");
                auto x = ReadNumber("player.getpos x"), y = ReadNumber("player.getpos y"), z = ReadNumber("player.getpos z");
                if (!x || !y || !z) throw se::InputError("can't read position");
                return { lvl, lvl, *x, *y, *z, "" };
            },
            [](const se::Spot& s) -> std::string {
                if (!s.area.empty() && CurrentLevelName() != s.area)
                    throw se::InputError("enter " + s.area + " first");
                RunMany({
                    "player.setpos x " + std::to_string((int)std::lround(s.x)),
                    "player.setpos y " + std::to_string((int)std::lround(s.y)),
                    "player.setpos z " + std::to_string((int)std::lround(s.z))
                });
                return "";
            });

        r.push_back(se::Row{
            .id = "World/Reveal all map markers", .label = "Reveal all map markers", .tab = "World",
            .desc = "Shows every place on the map. It can't be undone.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                RunObv("tmm 1");
                return std::string("All map markers revealed");
            }
        });

        r.push_back(se::Row{
            .id = "World/Hour", .label = "Hour", .tab = "World",
            .desc = "Time of day, 0 to 23.", .kind = se::Number, .min = 0, .max = 23,
            .run = [](double v) { RunObv("set gamehour to " + std::to_string(std::clamp((int)std::floor(v), 0, 23))); },
            .read = []() -> std::optional<double> {
                if (auto h = ReadNumber("show gamehour")) return std::floor(*h);
                return std::nullopt;
            }
        });

        r.push_back(se::Row{
            .id = "World/Time scale", .label = "Time scale", .tab = "World",
            .desc = "Game minutes per real minute. Normal is 30.", .kind = se::Number, .min = 1, .max = 1000,
            .run = [](double v) { RunObv("set timescale to " + std::to_string(std::clamp((int)std::floor(v), 1, 1000))); },
            .read = [] { return ReadNumber("show timescale"); }
        });

        r.push_back(se::Row{
            .id = "World/Weather", .label = "Weather", .tab = "World",
            .desc = "Left/Right picks, Enter applies.", .kind = se::Number, .min = 1, .max = 7,
            .options = { "Clear=1", "Cloudy=2", "Overcast=3", "Fog=4", "Rain=5", "Thunderstorm=6", "Snow=7" },
            .run = [](double v) { g_weatherChoice = std::clamp((int)std::lround(v), 1, 7); },
            .read = []() -> std::optional<double> { return (double)g_weatherChoice; }
        });

        r.push_back(se::Row{
            .id = "World/Apply the weather", .label = "Apply the weather", .tab = "World",
            .desc = "Changes the weather now.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                int w = std::clamp(g_weatherChoice, 1, 7);
                std::string hex = FormHex(kWeatherForms[w - 1]);
                if (hex.empty()) throw se::InputError("Weather not found.");
                RunObv("forceweather " + hex);
                if (g_weatherLockWanted) g_weatherLockHex = hex;
                return std::string("Weather: ") + kWeatherNames[w - 1];
            }
        });

        r.push_back(se::Row{
            .id = "World/Lockpicks never break (experiment)", .label = "Lockpicks never break (experiment)", .tab = "World",
            .desc = "Lockpicks don't break while you pick a lock.", .kind = se::Toggle,
            .run = [](double) {
                g_lockbreakWanted = true;
                if (!g_lockbreakApplied) { g_lockbreakApplied = true; ScaleGmst({ "fLockPickBreakBase", "fLockPickBreakMult" }, 0.0); }
            },
            .off = [] {
                g_lockbreakWanted = false;
                if (Ready() && g_lockbreakApplied) { ScaleGmst({ "fLockPickBreakBase", "fLockPickBreakMult" }, 1.0); g_lockbreakApplied = false; }
            },
            .read = []() -> std::optional<double> { return g_lockbreakWanted ? 1.0 : 0.0; }
        });

        r.push_back(se::Row{
            .id = "World/Bounty", .label = "Bounty", .tab = "World",
            .desc = "Your bounty in gold.", .kind = se::Number, .min = 0, .max = 100000,
            .run = [](double v) { RunObv("player.setcrimegold " + std::to_string(std::clamp((int)std::floor(v), 0, 100000))); },
            .read = [] { return ReadNumber("player.getcrimegold"); }
        });

        r.push_back(se::Row{
            .id = "World/Clear bounty", .label = "Clear bounty", .tab = "World",
            .desc = "Sets your bounty to 0.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                RunObv("player.setcrimegold 0");
                ScheduleValueRefresh();
                return std::string("Bounty cleared");
            }
        });

        // ---- Quests (2) ----
        r.push_back(se::Row{
            .id = "Quests/Quest list", .label = "Quest list", .tab = "Quests",
            .desc = "Running quests, their stages, completing them.", .kind = se::List,
            .verbs = { "Complete" },
            .act = [](double, const std::string&, const std::string& key) {
                if (key.empty()) throw se::InputError("pick an entry first");
                size_t n = 1;
                for (const auto& q : kQuests)
                {
                    if (ResolvePlugin(q.plugin) < 0) continue;
                    if (key == "#" + std::to_string(n) || key == q.edid)
                    {
                        RunObv(std::string("completequest ") + q.edid);
                        return std::string("Quest completed");
                    }
                    n++;
                }
                throw se::InputError("no entry " + key);
            },
            .entries = [](const std::string&) {
                std::vector<se::Entry> out;
                size_t n = 1;
                for (const auto& q : kQuests)
                    if (ResolvePlugin(q.plugin) >= 0)
                        out.push_back({ "#" + std::to_string(n++), q.name });
                return out;
            }
        });

        r.push_back(se::Row{
            .id = "Quests/Move to the quest target", .label = "Move to the quest target", .tab = "Quests",
            .desc = "Takes you to the target of your active quest.", .kind = se::Action, .act = moveToQuestTarget
        });

        // ---- Sandbox (17) ----
        r.push_back(se::Row{
            .id = "Sandbox/Spawn creatures and people", .label = "Spawn creatures and people", .tab = "Sandbox",
            .desc = "Search every creature and person and place them next to you.", .kind = se::List,
            .verbs = { "Spawn" },
            .act = [](double, const std::string&, const std::string& key) {
                if (key.empty()) throw se::InputError("pick an entry first");
                for (const auto& sp : kSpawns)
                {
                    if (FormKey(sp.plugin, sp.localId) == key)
                    {
                        std::string hex = FormHex(sp.plugin, sp.localId);
                        if (hex.empty()) throw se::InputError("This plugin is not loaded.");
                        RunObv("player.placeatme " + hex + " 1");
                        return std::string("Spawned 1 x ") + sp.name;
                    }
                }
                throw se::InputError("no entry " + key);
            },
            .entries = [](const std::string&) {
                std::vector<se::Entry> out;
                out.reserve(std::size(kSpawns));
                for (const auto& sp : kSpawns)
                    if (ResolvePlugin(sp.plugin) >= 0)
                        out.push_back({ FormKey(sp.plugin, sp.localId), sp.name });
                return out;
            }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Spawn a horse", .label = "Spawn a horse", .tab = "Sandbox",
            .desc = "A paint horse next to you.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                std::string hex = FormHex(kHorsePaint);
                if (hex.empty()) throw se::InputError("Paint horse could not be resolved.");
                RunObv("player.placeatme " + hex + " 1");
                return std::string("Spawned 1 x ") + kHorsePaintName;
            }
        });

        static constexpr double kSizes[] = { 0.50, 0.75, 1.00, 1.25, 1.50, 2.00 };
        r.push_back(se::Row{
            .id = "Sandbox/Player size", .label = "Player size", .tab = "Sandbox",
            .desc = "Makes you smaller or bigger.", .kind = se::Number, .min = 1, .max = 6,
            .options = { "0.50x=1", "0.75x=2", "Normal=3", "1.25x=4", "1.50x=5", "2x=6" }, .def = 3,
            .run = [](double v) {
                int i = std::clamp((int)std::lround(v), 1, 6);
                g_sizeChoice = i; g_sizeApplied = i; g_sizeReadOnce = true;
                char cmd[32]; sprintf_s(cmd, "player.setscale %.2f", kSizes[i - 1]);
                RunObv(cmd);
            },
            .off = [] {
                g_sizeChoice = 3;
                if (Ready() && g_sizeApplied != 3) { RunObv("player.setscale 1.00"); g_sizeApplied = 3; }
            },
            .read = []() -> std::optional<double> {
                if (!g_sizeReadOnce)
                {
                    g_sizeReadOnce = true;
                    if (auto sc = ReadNumber("player.getscale"))
                        for (int i = 0; i < 6; i++)
                            if (std::abs(*sc - kSizes[i]) < 0.02) { g_sizeChoice = i + 1; g_sizeApplied = i + 1; break; }
                }
                return (double)g_sizeChoice;
            }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Unlimited magicka", .label = "Unlimited magicka", .tab = "Sandbox",
            .desc = "Your magicka refills all the time.", .kind = se::Toggle,
            .run = [](double) { g_magickaOn = true; },
            .off = [] { g_magickaOn = false; },
            .read = []() -> std::optional<double> { return g_magickaOn ? 1.0 : 0.0; }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Unlimited arrows", .label = "Unlimited arrows", .tab = "Sandbox",
            .desc = "The equipped arrows never run out (topped up to 50).", .kind = se::Toggle,
            .run = [](double) { g_arrowsOn = true; },
            .off = [] { g_arrowsOn = false; },
            .read = []() -> std::optional<double> { return g_arrowsOn ? 1.0 : 0.0; }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Level up", .label = "Level up", .tab = "Sandbox",
            .desc = "Raises your level by one.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                auto lv = ReadNumber("player.getlevel");
                if (!lv) throw se::InputError("Can't read the value.");
                int next = std::clamp((int)std::floor(*lv) + 1, 1, 255);
                RunObv("player.setlevel " + std::to_string(next));
                ScheduleValueRefresh();
                return "Level " + std::to_string(next);
            }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Change race and appearance", .label = "Change race and appearance", .tab = "Sandbox",
            .desc = "Opens the game's race and appearance screen. A new race can change your attributes and skills.",
            .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) { RunObv("showracemenu"); return std::string("Done."); }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Change class", .label = "Change class", .tab = "Sandbox",
            .desc = "Opens the game's class screen.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) { RunObv("showclassmenu"); return std::string("Done."); }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Change birthsign", .label = "Change birthsign", .tab = "Sandbox",
            .desc = "Opens the game's birthsign screen.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) { RunObv("showbirthsignmenu"); return std::string("Done."); }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Freeze time", .label = "Freeze time", .tab = "Sandbox",
            .desc = "The clock stops. Saves made meanwhile keep the frozen clock: turn it off before saving.", .kind = se::Toggle,
            .run = [](double) {
                g_freezeTimeWanted = true;
                if (!g_freezeTimeApplied)
                {
                    if (auto ts = ReadNumber("show timescale"); ts && *ts > 0.0) g_savedTimescale = *ts;
                    RunObv("set timescale to 0");
                    g_freezeTimeApplied = true;
                }
            },
            .off = [] {
                g_freezeTimeWanted = false;
                if (Ready() && g_freezeTimeApplied)
                {
                    RunObv("set timescale to " + std::to_string((int)std::floor(g_savedTimescale)));
                    g_freezeTimeApplied = false;
                }
            },
            .read = []() -> std::optional<double> { return g_freezeTimeWanted ? 1.0 : 0.0; }
        });

        static constexpr int kTodHours[] = { 6, 12, 19, 0 };
        r.push_back(se::Row{
            .id = "Sandbox/Time of day", .label = "Time of day", .tab = "Sandbox",
            .desc = "Left/Right jumps to the time.", .kind = se::Number, .min = 1, .max = 4,
            .options = { "Dawn=1", "Noon=2", "Dusk=3", "Midnight=4" },
            .run = [](double v) {
                int i = std::clamp((int)std::lround(v), 1, 4);
                g_todChoice = i;
                RunObv("set gamehour to " + std::to_string(kTodHours[i - 1]));
                ScheduleValueRefresh();
            },
            .read = []() -> std::optional<double> { return (double)g_todChoice; }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Keep the weather", .label = "Keep the weather", .tab = "Sandbox",
            .desc = "Holds the weather picked on the World tab.", .kind = se::Toggle,
            .run = [](double) {
                g_weatherLockWanted = true;
                if (!g_weatherLockApplied)
                {
                    int w = std::clamp(g_weatherChoice, 1, 7);
                    g_weatherLockHex = FormHex(kWeatherForms[w - 1]);
                    if (g_weatherLockHex.empty()) throw std::runtime_error("weather form could not be resolved");
                    g_lastWeatherAt = 0;
                    g_weatherLockApplied = true;
                }
            },
            .off = [] {
                g_weatherLockWanted = false;
                if (Ready() && g_weatherLockApplied) { RunObv("releaseweatheroverride"); g_weatherLockApplied = false; }
            },
            .read = []() -> std::optional<double> { return g_weatherLockWanted ? 1.0 : 0.0; }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Hide grass", .label = "Hide grass", .tab = "Sandbox",
            .desc = "Removes the grass and small plants, for a clear view.", .kind = se::Toggle,
            .run = [](double) {
                g_hideGrassWanted = true;
                if (!g_hideGrassApplied) { ExecUE("grass.DensityScale 0"); ExecUE("foliage.DensityScale 0"); g_hideGrassApplied = true; }
            },
            .off = [] {
                g_hideGrassWanted = false;
                if (Ready() && g_hideGrassApplied) { ExecUE("grass.DensityScale 1"); ExecUE("foliage.DensityScale 1"); g_hideGrassApplied = false; }
            },
            .read = []() -> std::optional<double> { return g_hideGrassWanted ? 1.0 : 0.0; }
        });

        r.push_back(ConsoleSwitch("Sandbox/Enemies don't fight back (experiment)", "Sandbox", "Enemies don't fight back (experiment)",
            "Characters don't attack (the game's combat AI is off).", "tcai"));

        r.push_back(se::Row{
            .id = "Sandbox/Hide the HUD", .label = "Hide the HUD", .tab = "Sandbox",
            .desc = "Hides the compass, bars and icons, for screenshots.", .kind = se::Toggle,
            .run = [](double) { g_hideHudWanted = true; if (!g_hideHudApplied) { SetHudVisible(false); g_hideHudApplied = true; } },
            .off = [] { g_hideHudWanted = false; if (Ready() && g_hideHudApplied) { SetHudVisible(true); g_hideHudApplied = false; } },
            .read = []() -> std::optional<double> { return g_hideHudWanted ? 1.0 : 0.0; }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Save this spot", .label = "Save this spot", .tab = "Sandbox",
            .desc = "Remembers where you stand (outdoors only).", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                std::string lvl = CurrentLevelName();
                if (lvl.empty() || lvl.find("Dungeon") != std::string::npos || ReadNumber("player.getinworldspace Tamriel").value_or(0.0) < 1.0)
                    return std::string("Only outdoors.");
                auto x = ReadNumber("player.getpos x"), y = ReadNumber("player.getpos y");
                if (!x || !y) return std::string("Can't read the value.");
                g_spot = { true, *x, *y, lvl };
                return std::string("Spot saved");
            }
        });

        r.push_back(se::Row{
            .id = "Sandbox/Return to the saved spot", .label = "Return to the saved spot", .tab = "Sandbox",
            .desc = "Takes you back to the saved spot, in the same area of the world.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                if (!g_spot.valid) return std::string("No spot saved yet.");
                if (CurrentLevelName() != g_spot.level || ReadNumber("player.getinworldspace Tamriel").value_or(0.0) < 1.0)
                    return std::string("Only in the same area as the saved spot.");
                RunMany({
                    "player.setpos x " + std::to_string((int)std::floor(g_spot.x)),
                    "player.setpos y " + std::to_string((int)std::floor(g_spot.y))
                });
                return std::string("Back at the saved spot");
            }
        });

        // ---- Settings (1) ----
        r.push_back(se::Row{
            .id = "Settings/Turn all cheats off", .label = "Turn all cheats off", .tab = "Settings",
            .desc = "God mode, game-setting cheats and toggles back to normal.", .kind = se::Action,
            .act = [](double, const std::string&, const std::string&) {
                se::SwitchAllOff();
                if (IsGodModeOn()) SetGodMode(false);
                return std::string("All cheats off");
            }
        });

        return r;
    }

    bool IsModEnabledOnDisk()
    {
        wchar_t exePath[MAX_PATH] = L"";
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring dir(exePath);
        size_t sep = dir.find_last_of(L"\\/");
        if (sep == std::wstring::npos) return false;
        dir = dir.substr(0, sep + 1);
        std::wstring modDir = dir + L"ue4ss\\Mods\\ORCheatMenu\\";
        if (GetFileAttributesW((modDir + L"Scripts\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES) return false;
        if (GetFileAttributesW((modDir + L"enabled.txt").c_str()) != INVALID_FILE_ATTRIBUTES) return true;
        std::string modsTxt;
        if (!ReadBinaryFile(dir + L"ue4ss\\Mods\\mods.txt", modsTxt)) return false;
        size_t pos = 0;
        while (pos < modsTxt.size())
        {
            size_t e = modsTxt.find_first_of("\r\n", pos);
            std::string line = modsTxt.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
            pos = e == std::string::npos ? modsTxt.size() : modsTxt.find_first_not_of("\r\n", e);
            if (auto sc = line.find(';'); sc != std::string::npos) line.resize(sc);
            auto col = line.find(':');
            if (col == std::string::npos) continue;
            if (_stricmp(se::Trim(line.substr(0, col)).c_str(), "ORCheatMenu") == 0 && se::Trim(line.substr(col + 1)) == "1")
                return true;
        }
        return false;
    }

    const se::Refuse REFUSE = { { L"*" }, {} };
    void* ResolveFrame() { return Base() + ENGINE_TICK.rva; }
}

se::Game ORMake()
{
    se::Game g;
    g.name = "Oblivion Remastered";
    g.version = [] { return std::string("1.512.105.0"); };
    g.state = State;
    g.rows = MakeRows();
    g.frame = {
        { "sandbox upkeep", { "Sandbox/Unlimited magicka", "Sandbox/Unlimited arrows", "Sandbox/Keep the weather" }, UpkeepTick }
#ifdef HUB_PROBE
        , { "probe", {}, ProbeTick }
#endif
    };
    return g;
}

#ifndef SE_TEST
extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool hooked = false;
    if (hooked) return se::Start(pipeName, ORMake, ResolveFrame, REFUSE);
    std::string why = Identity(Base());
    if (!why.empty()) { se::Log("refused: " + why); return 2; }
    if (se::BlockedModuleLoaded(se::LoadedModules(), { {}, { L"ue4ss.dll" } }) && IsModEnabledOnDisk())
    {
        se::Log("refused: UE4SS with ORCheatMenu is enabled; disable it or connect through the mod bridge");
        return 2;
    }
    if (!se::Detour(Base() + CONSOLE_VPRINT.rva, (void*)&ConsoleVPrintDetour, (void**)&g_origVPrint)) return 2;
    g_processEvent = (ProcessEventFn)(Base() + PROCESS_EVENT.rva);
    g_gameAlloc = (GameAllocFn)(Base() + GAME_ALLOC_RVA);
    g_execConsole = (ExecConsoleFn)(Base() + EXEC_CONSOLE.rva);
    hooked = true;
    se::Log("ConsoleVPrint detour on, hooking UEngine::Tick");
    return se::Start(pipeName, ORMake, ResolveFrame, REFUSE);
}
#endif

#ifdef SE_TEST
std::string ORTestParseNumber(const std::string& consoleOut)
{
    auto v = ParseTrailingNumber(consoleOut);
    return v ? se::NumStr(*v) : "";
}
#endif
