// G1R.Module: Gothic 1 Remake rows on SeHost, injected after the game started; no mod. It calls the game's own
// functions through UObject::ProcessEvent: the Marvin Mode command classes (G1R\Script\CheatMode\Commands, e.g.
// UGodCommand.ExecuteCommand) and the native UCheatModeHelper functions, without opening Marvin Mode.
// Outside THQ's modding policy (injected code); the user's decision of 2026-12-01.
// No PDB; found by reading the running game from outside (exe PE stamp 0x7FEB22FE, file date 2026-11-21):
//   NamePoolData .data rva 0x9DFFD80 (Blocks at +0x10; entry = 2-byte header, bit 0 wide, length = header >> 6)
//   GUObjectArray.ObjObjects rva 0x9EB6BD0 (chunk table, 0x10000 items of 0x18 bytes a chunk)
//   UObject::ProcessEvent rva 0x13A6B40 (UObject vtable slot 0x4D)
//   UObject: flags +8, index +0xC, class +0x10, name +0x18, outer +0x20. UStruct: super +0x40.
//   UFunction: parameter size +0xB6, return value offset +0xB8.
// FRAME: the game has no known per-frame function, so the module detours ProcessEvent and, on the game window's
// thread and at most every 15 ms, calls its own Pump(), which is the function SeHost hooks.
#include "host.h"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <map>
#include <tuple>
#include <memory>
#include <unordered_map>
#include <set>
#include <cmath>

// The text of a name pool entry; wide names keep their low bytes only (class and function names are ASCII).
std::string G1RDecodeName(const unsigned char* e)
{
    uint16_t h = *(const uint16_t*)e;
    int len = h >> 6;
    std::string s;
    for (int i = 0; i < len; i++) s += (char)((h & 1) ? e[2 + i * 2] : e[2 + i]);
    return s;
}

namespace
{
    struct Site { uint32_t rva; unsigned char bytes[16]; };
    constexpr Site PROCESS_EVENT{ 0x13A6B40, { 0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x70 } };
    constexpr uint32_t NAME_POOL = 0x9DFFD80, OBJECTS = 0x9EB6BD0;

    BYTE* Base() { return (BYTE*)GetModuleHandleW(nullptr); }

    std::string Identity(BYTE* base)
    {
        auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        if (nt->FileHeader.TimeDateStamp != 0x7FEB22FE || nt->OptionalHeader.SizeOfImage != 0xAB19000)
            return "this is not the Gothic 1 Remake build the hub knows (PE stamp 7FEB22FE)";
        if (memcmp(base + PROCESS_EVENT.rva, PROCESS_EVENT.bytes, sizeof PROCESS_EVENT.bytes) != 0)
            return "the game's ProcessEvent holds other bytes (hooked, or another build)";
        return "";
    }

    struct FName { uint32_t index; int32_t number; };
    struct UObject { void** vtable; uint32_t flags; int32_t index; UObject* cls; FName name; UObject* outer; };
    struct Item { UObject* object; int32_t flags, cluster, serial, pad; };
    struct ObjectArray { Item** chunks; Item* preallocated; int32_t max, num, maxChunks, numChunks; };
    static_assert(sizeof(Item) == 0x18 && sizeof(UObject) == 0x28);
    constexpr uint32_t RF_ClassDefaultObject = 0x10;

    std::string Text(FName n)
    {
        BYTE* block = *(BYTE**)(Base() + NAME_POOL + 0x10 + (size_t)(n.index >> 16) * 8);
        return G1RDecodeName(block + (size_t)(n.index & 0xFFFF) * 2);
    }

    // As the engine prints it: a numbered name is "Base_<number - 1>" (GE_Skill_Mage_Circle_1 is "GE_Skill_Mage_Circle" number 2).
    std::string Name(const UObject* o) { return o->name.number ? Text(o->name) + "_" + std::to_string(o->name.number - 1) : Text(o->name); }

    UObject* Super(UObject* cls) { return *(UObject**)((BYTE*)cls + 0x40); }

    bool IsA(UObject* o, UObject* cls)
    {
        for (UObject* c = o->cls; c; c = Super(c)) if (c == cls) return true;
        return false;
    }

    template <class F> void EachObject(F f)
    {
        auto* a = (ObjectArray*)(Base() + OBJECTS);
        for (int i = 0; i < a->num; i++)
            if (UObject* o = a->chunks[i / 0x10000][i % 0x10000].object)
                if (f(o)) return;
    }

    // Classes live as long as the game runs (script classes included: no hot reload in the shipping game).
    UObject* Class(const std::string& name)
    {
        static std::unordered_map<std::string, UObject*> cache;
        if (auto it = cache.find(name); it != cache.end()) return it->second;
        UObject* found = nullptr;
        EachObject([&](UObject* o) {
            if (!o->cls || Name(o) != name) return false;
            std::string kind = Name(o->cls);
            if (kind != "Class" && kind != "ASClass") return false;
            found = o;
            return true;
        });
        if (!found) throw se::InputError("the game has no class " + name);
        return cache[name] = found;
    }

    UObject* Function(UObject* cls, const std::string& name)
    {
        static std::map<std::pair<UObject*, std::string>, UObject*> cache;
        auto key = std::make_pair(cls, name);
        if (auto it = cache.find(key); it != cache.end()) return it->second;
        UObject* found = nullptr;
        for (UObject* c = cls; c && !found; c = Super(c))
            EachObject([&](UObject* o) {
                if (o->outer != c || Name(o) != name || Name(o->cls).find("Function") == std::string::npos) return false;
                found = o;
                return true;
            });
        if (!found) throw std::runtime_error(Name(cls) + " has no function " + name);
        return cache[key] = found;
    }

    // A live object of the class: an instance when one exists (newest first is not needed: one per world), else the
    // class default object. Looked up on every call: instances die with their world.
    UObject* Instance(UObject* cls)
    {
        // The last answer is kept while its slot in the object array still holds it (a walk over 200,000 objects
        // per call is too slow for rows that run every frame); a miss is looked up again at most twice a second.
        struct Kept { UObject* object; int32_t index; DWORD at; bool cdo; };
        static std::unordered_map<UObject*, Kept> kept;
        auto* a = (ObjectArray*)(Base() + OBJECTS);
        Kept& k = kept[cls];
        if (k.object && k.index < a->num && a->chunks[k.index / 0x10000][k.index % 0x10000].object == k.object && IsA(k.object, cls)
            && !(k.object->flags & RF_ClassDefaultObject))
            return k.object;
        DWORD now = GetTickCount();
        if (k.at && now - k.at < 500) return k.cdo ? k.object : nullptr; // a live instance that left its slot may be freed
        UObject *inst = nullptr, *cdo = nullptr;
        EachObject([&](UObject* o) {
            if (!o->cls || !IsA(o, cls)) return false;
            if (o->flags & RF_ClassDefaultObject) { if (o->cls == cls) cdo = o; return false; }
            inst = o;
            return true;
        });
        UObject* r = inst ? inst : cdo;
        k = { r, r ? r->index : 0, now, r == cdo };
        return r;
    }

    using ProcessEventFn = void(__fastcall*)(UObject*, UObject*, void*);
    ProcessEventFn g_processEvent; // the trampoline: the game's own ProcessEvent

    // The function's parameter block, zeroed, with room to spare.
    struct Params
    {
        UObject* fn;
        std::vector<BYTE> mem;
        explicit Params(UObject* f) : fn(f), mem((size_t)*(uint16_t*)((BYTE*)f + 0xB6) + 0x40) {}
        template <class T> T& at(size_t off) { return *(T*)(mem.data() + off); }
        template <class T> T ret() { return at<T>(*(uint16_t*)((BYTE*)fn + 0xB8)); }
        void call(UObject* self) { g_processEvent(self, fn, mem.data()); }
    };

    // FString / TArray as the engine lays them out; the memory is ours: the callee copies or only reads its inputs.
    struct FString { const wchar_t* data; int32_t num, max; };
    struct FArray { void* data; int32_t num, max; };

    // The world's cheat subsystem: the module's world context, and the sign that a save is loaded.
    UObject* Subsystem()
    {
        UObject* s = Instance(Class("CheatModeSubsystem"));
        return s && !(s->flags & RF_ClassDefaultObject) ? s : nullptr;
    }

    bool InGame()
    {
        UObject* s = Subsystem();
        for (UObject* o = s; o; o = o->outer)
            if (!o->outer) return Name(o).find("MenuMap") == std::string::npos;
        return false;
    }

    bool Ready();

    std::string State()
    {
        static DWORD at; static bool in;
        if (DWORD now = GetTickCount(); !at || now - at > 1000) { at = now; in = Ready(); }
        return in ? "Running" : "Main menu or loading";
    }

    // A Marvin Mode command's ExecuteCommand(TArray<FString> args) -> bool, on the live command object or the class default.
    bool Command(const char* cls, const std::vector<std::wstring>& args)
    {
        UObject* c = Class(cls);
        UObject* self = Instance(c);
        if (!self) throw std::runtime_error(std::string(cls) + " has no object");
        std::vector<FString> strs;
        for (auto& a : args) strs.push_back({ a.c_str(), (int32_t)a.size() + 1, (int32_t)a.size() + 1 });
        Params p(Function(c, "ExecuteCommand"));
        p.at<FArray>(0) = { strs.data(), (int32_t)strs.size(), (int32_t)strs.size() };
#ifdef G1R_TRACE
        se::Log(std::string("call ") + cls + ".ExecuteCommand on " + Name(self) + ", " + std::to_string(args.size()) + " args");
#endif
        p.call(self);
#ifdef G1R_TRACE
        se::Log(std::string("back from ") + cls + ": " + (p.ret<bool>() ? "true" : "false"));
#endif
        return p.ret<bool>();
    }

    void Must(bool ok) { if (!ok) throw se::InputError("the game refused the command"); }

    using se::Fields;

    std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }

    // The class default object: the "self" of a static function.
    UObject* Cdo(UObject* cls)
    {
        static std::unordered_map<UObject*, UObject*> cache;
        if (auto it = cache.find(cls); it != cache.end()) return it->second;
        UObject* found = nullptr;
        EachObject([&](UObject* o) { if (o->cls != cls || !(o->flags & RF_ClassDefaultObject)) return false; found = o; return true; });
        if (!found) throw std::runtime_error(Name(cls) + " has no default object");
        return cache[cls] = found;
    }

    // The name of a class's property as the engine holds it (the game's scripts compare names without case).
    // FField: next +0x18, name +0x20; UStruct: first property +0x50.
    FName PropName(UObject* cls, const char* name)
    {
        for (UObject* c = cls; c; c = Super(c))
            for (BYTE* f = *(BYTE**)((BYTE*)c + 0x50); f; f = *(BYTE**)(f + 0x18))
                if (_stricmp(Text(*(FName*)(f + 0x20)).c_str(), name) == 0) return *(FName*)(f + 0x20);
        throw std::runtime_error(Name(cls) + " has no property " + name);
    }

    UObject* World()
    {
        if (UObject* s = Subsystem()) return s;
        throw se::InputError("load a save first");
    }

    // UGameplayStatics::GetPlayerCharacter. shortcut: while riding this is the mount, not its rider (the Cheat Menu
    // looks the rider up); add that when riding matters.
    UObject* Hero()
    {
        UObject* lib = Class("GameplayStatics");
        Params p(Function(lib, "GetPlayerCharacter"));
        p.at<UObject*>(0) = World();
        p.call(Cdo(lib));
        if (UObject* h = p.ret<UObject*>()) return h;
        throw se::InputError("load a save first");
    }

    UObject* HeroAsc()
    {
        UObject* lib = Class("GothicGASLibrary");
        Params p(Function(lib, "GetAbilitySystemComponent"));
        p.at<UObject*>(0) = Hero();
        p.call(Cdo(lib));
        if (UObject* a = p.ret<UObject*>()) return a;
        throw std::runtime_error("the hero has no ability system");
    }

    // UAngelscriptAbilitySystemComponent's attribute calls: (set class @0, attribute name @8, float @0x10) -> @0x14.
    Params AttrCallOn(UObject* asc, const char* fn, const char* set, const char* attr, float value)
    {
        Params p(Function(Class("AngelscriptAbilitySystemComponent"), fn));
        p.at<UObject*>(0) = Class(set);
        p.at<FName>(8) = PropName(Class(set), attr);
        p.at<float>(0x10) = value;
        p.call(asc);
        return p;
    }

    Params AttrCall(const char* fn, const char* set, const char* attr, float value) { return AttrCallOn(HeroAsc(), fn, set, attr, value); }

    double Attr(const char* set, const char* attr) { return AttrCall("GetAttributeCurrentValue", set, attr, -1).at<float>(0x14); }

    double BaseAttr(const char* set, const char* attr)
    {
        Params p = AttrCall("TryGetAttributeBaseValue", set, attr, -1);
        if (!p.at<bool>(0x14)) throw std::runtime_error(std::string(attr) + ": no base value");
        return p.at<float>(0x10);
    }

    void SetAttr(const char* set, const char* attr, double value)
    {
        if (!AttrCall("TrySetAttributeBaseValue", set, attr, (float)value).at<bool>(0x14))
            throw std::runtime_error(std::string(attr) + ": the game refused the value");
    }

    // The game's script helpers on the hero's character state (static script functions: state @0, amount @8, world @0x10).
    template <class T> void StateCall(const char* fn, T amount)
    {
        UObject* hero = Hero();
        Params get(Function(Class("GothicCharacter"), "BP_GetCharacterState"));
        get.call(hero);
        UObject* state = get.ret<UObject*>();
        if (!state) throw std::runtime_error("the hero has no character state");
        UObject* lib = Class("Module_GAS_GASCharacterStateMixinsStatics");
        Params p(Function(lib, fn));
        p.at<UObject*>(0) = state;
        p.at<T>(8) = amount;
        p.at<UObject*>(0x10) = World();
        p.call(Cdo(lib));
    }

    UObject* GameTime()
    {
        if (UObject* t = Instance(Class("GameTimeSubsystem")); t && !(t->flags & RF_ClassDefaultObject)) return t;
        throw se::InputError("load a save first");
    }

    // Running: the world is up, the hero exists and the game clock runs. (The world's subsystems come up some
    // seconds before the hero: rows read at that moment answered "load a save first", seen 2026-12-01.)
    // After a load the game shows its loading picture until a key is pressed; the hero exists by then but still has
    // default stats (strength 10, level 0: seen 2026-12-01). So a hero counts as loaded once the game clock has moved
    // while he existed, and stays loaded (a pause menu later must not switch the cheats off).
    bool Ready()
    {
        static UObject* loadedHero;
        static UObject* seenHero;
        static float seenTime;
        if (!InGame()) { loadedHero = seenHero = nullptr; return false; }
        try
        {
            UObject* hero = Hero();
            if (hero == loadedHero) return true;
            Params p(Function(Class("GameTimeSubsystem"), "GetCurrentGameTimeInRealTime"));
            p.call(GameTime());
            float now = p.ret<float>();
            bool moved = hero == seenHero && now != seenTime;
#ifdef G1R_TRACE
            se::Log("game time " + std::to_string(now) + (moved ? " moved" : ""));
#endif
            seenHero = hero; seenTime = now;
            if (moved) loadedHero = hero;
            return moved;
        }
        catch (const std::exception&) { return false; }
    }

    void Simple(UObject* self, const char* cls, const char* fn) { Params p(Function(Class(cls), fn)); p.call(self); }

    // A stat as a number row. how: 0 set the base value (plus `also`, the current value that follows a maximum),
    // 1..3 the game's own increase effects, as a teacher does (strength, dexterity, max mana).
    se::Row Stat(const char* id, const char* label, const char* set, const char* attr, double max, int how, const char* also = nullptr)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = "Stats"; r.kind = se::Number; r.min = 0; r.max = max;
        r.read = [set, attr]() -> std::optional<double> { return Attr(set, attr); };
        r.run = [set, attr, how, also](double v) {
            double cur = Attr(set, attr);
            if (cur < 0 || v == cur) return;
            if (how == 1) StateCall<double>("IncreaseStrengthAttributeBy", v - cur);
            else if (how == 2) StateCall<double>("IncreaseDexterityAttributeBy", v - cur);
            else if (how == 3) StateCall<double>("IncreaseMaxManaAttributeBy", v - cur);
            else SetAttr(set, attr, BaseAttr(set, attr) + (v - cur)); // onto the base value: cur includes equipment bonuses
            if (also) SetAttr(set, also, Attr(set, attr));
        };
        return r;
    }

    // An attribute held at a high value while the switch is on; the value from before comes back when it goes off.
    se::Row Hold(const char* id, const char* label, const char* set, const char* attr, double high, const char* desc)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = "Player"; r.desc = desc; r.kind = se::Toggle;
        auto before = std::make_shared<std::optional<double>>();
        auto last = std::make_shared<DWORD>(0);
        r.run = [=](double) {
            DWORD now = GetTickCount();
            if (*last && now - *last < 1000) return;
            *last = now;
            if (!*before) *before = BaseAttr(set, attr);
            if (BaseAttr(set, attr) != high) SetAttr(set, attr, high);
        };
        r.off = [=] {
            *last = 0;
            if (!*before) return;
            double b = **before;
            before->reset();
            if (InGame()) SetAttr(set, attr, b);
        };
        return r;
    }

    void Fill(const char* set, const char* attr, const char* maxAttr)
    {
        double max = Attr(set, maxAttr);
        if (max >= 0 && Attr(set, attr) < max) SetAttr(set, attr, max);
    }

    // Every item the game's own cheat helper lists, read once (the helper's array stays allocated: a few kilobytes).
    const std::vector<std::string>& ItemCodes()
    {
        static std::vector<std::string> codes;
        if (!codes.empty()) return codes;
        UObject* helper = Class("CheatModeHelper");
        Params p(Function(helper, "GetAllSpawnableItems"));
        p.call(Cdo(helper));
        FArray a = p.at<FArray>(0x10);
        for (int i = 0; i < a.num && i < 20000; i++)
            if (UObject* o = ((UObject**)a.data)[i]) codes.push_back(Name(o->cls));
        std::sort(codes.begin(), codes.end());
        return codes;
    }

    void GiveItem(const std::string& code, int n)
    {
        UObject* item = Class(code);
        bool isItem = false;
        for (UObject* c = item; c && !isItem; c = Super(c)) isItem = c == Class("ItemDefinition");
        if (!isItem) throw se::InputError(code + " is not an item");
        UObject* helper = Class("CheatModeHelper");
        Params p(Function(helper, "AddItemsToInventory"));
        p.at<UObject*>(0) = World();
        p.at<UObject*>(8) = item;
        p.at<int32_t>(0x10) = n;
        p.call(Cdo(helper));
    }

    // Standing points from the Cheat Menu's Teleport page (the game's own map data, world units).
    struct Place { const char* label; int x, y, z; };
    constexpr Place PLACES[] = {
        { "Exchange place (game start)", 103662, -58232, 2427 },
        { "Abandoned mine: entrance", 105219, -69218, 2226 },
        { "Old Camp: main gate", 118913, -96446, -5224 },
        { "Old Camp: second gate", 106902, -108145, -4701 },
        { "Old Camp: Fire Mages", 110420, -104999, -3003 },
        { "Old Mine: entrance area", 147464, -69762, -3585 },
        { "New Camp: entrance", 158959, -95041, -2550 },
        { "New Camp: tavern", 176009, -88039, -3 },
        { "New Camp: Water Mages", 183854, -103449, 155 },
        { "Free Mine: camp gate", 167208, -125385, 418 },
        { "Swamp Camp: entrance", 52381, -114515, -8902 },
        { "Swamp Camp: temple square", 45203, -112685, -8816 },
        { "Xardas' tower", 124303, -142828, 1523 },
        { "Sunken tower", 106736, -134991, 2505 },
        { "Stonehenge", 153087, -116414, -249 },
        { "Monastery ruins", 78222, -63368, -4735 },
        { "Castle ruins", 105191, -126969, 5543 },
        { "Harpy tower", 83680, -143848, 5381 },
        { "Troll canyon", 129389, -66133, 402 },
        { "Lighthouse", 74928, -85364, -3196 },
        { "Smugglers", 62390, -95777, -8840 },
        { "Nyras' focus stone", 48207, -102959, -3688 },
        { "Orc cemetery", 77470, -124893, -403 },
        { "Orc town: bridge", 131287, -127000, -846 },
        { "Sleeper temple: entrance", 155822, -144785, -596 },
        { "Tundra: Innos temple", 154257, -53619, 4031 },
        { "Tundra: plateau", 167926, -62466, 2086 },
        { "Tundra: waterfall", 157253, -70079, -2627 },
    };

#include "tables.inl"

    Params Fn(const char* cls, const char* fn) { return Params(Function(Class(cls), fn)); }

    UObject* HeroState()
    {
        Params get = Fn("GothicCharacter", "BP_GetCharacterState");
        get.call(Hero());
        if (UObject* s = get.ret<UObject*>()) return s;
        throw std::runtime_error("the hero has no character state");
    }

    // FProperty: offset in the object +0x44.
    size_t PropOffset(UObject* cls, const char* name)
    {
        for (UObject* c = cls; c; c = Super(c))
            for (BYTE* f = *(BYTE**)((BYTE*)c + 0x50); f; f = *(BYTE**)(f + 0x18))
                if (_stricmp(Text(*(FName*)(f + 0x20)).c_str(), name) == 0) return (size_t)*(int32_t*)(f + 0x44);
        throw std::runtime_error(Name(cls) + " has no property " + name);
    }

    // The number of an enum entry by name ("Sunny" or "EWeather::Sunny"). UEnum: names at +0x40, pairs of name and int64.
    int EnumValue(const char* enumName, const char* entry)
    {
        static std::map<std::string, int> cache;
        std::string key = std::string(enumName) + "::" + entry;
        if (auto it = cache.find(key); it != cache.end()) return it->second;
        UObject* e = nullptr;
        EachObject([&](UObject* o) { if (!o->cls || Name(o) != enumName || Name(o->cls) != "Enum") return false; e = o; return true; });
        if (!e) throw std::runtime_error(std::string("the game has no enum ") + enumName);
        FArray names = *(FArray*)((BYTE*)e + 0x40);
        if (names.num < 1 || names.num > 5000) throw std::runtime_error(std::string(enumName) + ": unexpected layout");
        for (int i = 0; i < names.num; i++)
        {
            BYTE* pair = (BYTE*)names.data + (size_t)i * 0x10;
            std::string t = Text(*(FName*)pair);
            if (t == entry || t == key) return cache[key] = (int)*(int64_t*)(pair + 8);
        }
        throw std::runtime_error(key + " not found");
    }

    // UGameplayStatics::GetAllActorsOfClass into our own buffer. shortcut: the engine empties the array it is given and
    // fills it without allocating while the result fits; 65,536 actors of one class is far above what a loaded area holds.
    std::vector<UObject*> Actors(const char* cls)
    {
        static std::vector<UObject*> buf(65536);
        Params p = Fn("GameplayStatics", "GetAllActorsOfClass");
        p.at<UObject*>(0) = World();
        p.at<UObject*>(8) = Class(cls);
        p.at<FArray>(0x10) = { buf.data(), 0, (int32_t)buf.size() };
        p.call(Cdo(Class("GameplayStatics")));
        FArray a = p.at<FArray>(0x10);
        if (a.data != buf.data() || a.num < 0 || a.num > (int32_t)buf.size()) throw std::runtime_error("the actor list did not fit");
        return std::vector<UObject*>(buf.begin(), buf.begin() + a.num);
    }

    // The game's script helpers on a character: (character @0, ..., world, result).
    bool CharBool(const char* fn, UObject* ch)
    {
        Params p = Fn("Module_GAS_GASCharacterMixinsStatics", fn);
        p.at<UObject*>(0) = ch; p.at<UObject*>(8) = World();
        p.call(Cdo(Class("Module_GAS_GASCharacterMixinsStatics")));
        return p.at<bool>(0x10);
    }

    bool CharTowards(const char* fn, UObject* ch, UObject* other)
    {
        Params p = Fn("Module_GAS_GASCharacterMixinsStatics", fn);
        p.at<UObject*>(0) = ch; p.at<UObject*>(8) = other; p.at<UObject*>(0x10) = World();
        p.call(Cdo(Class("Module_GAS_GASCharacterMixinsStatics")));
        return p.at<bool>(0x18);
    }

    float CharFloat(const char* fn, UObject* ch)
    {
        Params p = Fn("Module_GAS_GASCharacterMixinsStatics", fn);
        p.at<UObject*>(0) = ch; p.at<float>(8) = -1; p.at<UObject*>(0x10) = World();
        p.call(Cdo(Class("Module_GAS_GASCharacterMixinsStatics")));
        return p.at<float>(0x18);
    }

    // Kills through the game's script helper Kill(state, instant), as the Cheat Menu's "kill hostile" does. (The
    // KillTargeted command's debug effect made the character vanish while its state stayed alive, seen 2026-12-01.)
    void Kill(UObject* npc)
    {
        Params st = Fn("GothicCharacter", "BP_GetCharacterState");
        st.call(npc);
        UObject* state = st.ret<UObject*>();
        if (!state) return;
        Params p = Fn("Module_GAS_GASCharacterStateMixinsStatics", "Kill");
        p.at<UObject*>(0) = state; p.at<bool>(8) = true; p.at<UObject*>(0x10) = World();
        p.call(Cdo(Class("Module_GAS_GASCharacterStateMixinsStatics")));
    }

    // Hostile or angry characters near the hero; onlyHit: those that already lost health (one-hit kills).
    int KillHostiles(float range, bool onlyHit)
    {
        UObject* hero = Hero();
        int killed = 0;
        for (UObject* npc : Actors("GothicCharacter"))
        {
            if (!npc || npc == hero || CharBool("IsDead", npc)) continue;
            Params d = Fn("Actor", "GetDistanceTo");
            d.at<UObject*>(0) = hero;
            d.call(npc);
            if (d.at<float>(8) > range) continue;
            // as the Cheat Menu: one-hit kills count hostile and angry characters, "kill hostile" enemies and hostile ones
            // (angry would take a whole camp that is merely cross with the hero, seen 2026-12-02)
            if (!CharTowards("IsHostileTowards", npc, hero) && !CharTowards(onlyHit ? "IsAngryTowards" : "IsEnemyTowards", npc, hero)) continue;
            if (onlyHit)
            {
                float health = CharFloat("GetHealthAttribute", npc);
                if (health <= 0 || health >= CharFloat("GetMaxHealthAttribute", npc)) continue;
            }
            Kill(npc);
            killed++;
        }
        return killed;
    }

    void GodFlag(bool on)
    {
        Params p = Fn("CombatConfig", "SetGodMode");
        p.at<bool>(0) = on;
        p.call(Cdo(Class("CombatConfig")));
    }

    // Shared by God mode, No fall damage, Freeze time and Day speed.
    bool g_god, g_fallGod, g_frozen;
    double g_daySpeed = 1;
    DWORD g_landedAt;

    bool Every(DWORD& last, DWORD ms)
    {
        DWORD now = GetTickCount();
        if (last && now - last < ms) return false;
        last = now;
        return true;
    }

    se::Row Toggle(const char* id, const char* label, const char* tab, const char* desc, DWORD everyMs, std::function<void()> run, std::function<void()> off = nullptr)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Toggle;
        auto last = std::make_shared<DWORD>(0);
        r.run = [last, everyMs, run](double) { if (Every(*last, everyMs)) run(); };
        // off runs at the main menu too (quit with the switch on): each off checks InGame() itself where it needs the world
        r.off = [last, off] { *last = 0; if (off) off(); };
        return r;
    }

    se::Row Button(const char* id, const char* label, const char* tab, const char* verb, const char* desc, std::function<std::string()> act)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action; r.verbs = { verb };
        r.act = [act](double, const std::string&, const std::string&) { return act(); };
        return r;
    }

    const char* const WEATHERS[] = { "Sunny", "Cloudy", "Rain_Level1", "Rain_Level2", "Rain_Level3" };

    UObject* WeatherController()
    {
        auto list = Actors("GothicUltraDynamicController");
        if (list.empty() || !list[0]) throw se::InputError("no weather controller in this area");
        return list[0];
    }

    // The story subsystem of the loaded world. (GameStory.GetMainStory faulted when called right after a load, 2026-12-01.)
    UObject* Story()
    {
        if (UObject* st = Instance(Class("GameStory")); st && !(st->flags & RF_ClassDefaultObject)) return st;
        throw se::InputError("load a save first");
    }

    UObject* Quests()
    {
        if (UObject* q = Instance(Class("QuestSubsystem")); q && !(q->flags & RF_ClassDefaultObject)) return q;
        throw se::InputError("load a save first");
    }

    // The quests in a state, as "class name -> readable name". The game's array stays allocated (a few hundred bytes a call).
    std::vector<se::Entry> QuestList(const char* state)
    {
        Params p = Fn("QuestSubsystem", "GetAllQuestsInState");
        p.at<uint8_t>(0) = (uint8_t)EnumValue("EQuestState", state);
        p.call(Quests());
        FArray a = p.at<FArray>(8);
        std::vector<se::Entry> e;
        for (int i = 0; i < a.num && i < 5000; i++)
            if (UObject* q = ((UObject**)a.data)[i])
            {
                std::string code = Name(q->cls), label = code;
                if (label.compare(0, 6, "Quest_") == 0) label.erase(0, 6);
                std::replace(label.begin(), label.end(), '_', ' ');
                e.push_back({ code, label });
            }
        std::sort(e.begin(), e.end(), [](const se::Entry& x, const se::Entry& y) { return x.label < y.label; });
        return e;
    }

    std::string QuestAct(const std::string& key, bool complete)
    {
        if (key.empty()) throw se::InputError("pick a quest first");
        Params find = Fn("QuestSubsystem", "GetQuestByClass");
        find.at<UObject*>(0) = Class(key);
        find.call(Quests());
        UObject* quest = find.ret<UObject*>();
        if (!quest) throw se::InputError("that quest is not in this save");
        UObject* hero = Hero();
        auto state = [quest] { Params s = Fn("Quest", "GetState"); s.call(quest); return (int)s.at<uint8_t>(0); };
        auto call = [quest, hero](const char* fn) { Params c = Fn("Quest", fn); c.at<UObject*>(0) = hero; c.call(quest); };
        if (!complete) { call("RestartQuest"); return state() == EnumValue("EQuestState", "Running") ? "Quest restarted" : "The game did not restart the quest"; }
        if (state() == EnumValue("EQuestState", "Failed")) call("RestartQuest");
        call("SucceedQuest");
        return state() == EnumValue("EQuestState", "Succeeded") ? "Quest completed" : "The game did not complete the quest";
    }

    // Creatures the game can spawn: its SpawnAIAgentDefinition_<name> classes.
    const std::vector<std::string>& Creatures()
    {
        static std::vector<std::string> list;
        if (!list.empty()) return list;
        UObject* base = Class("SpawnAIAgentDefinition");
        const std::string prefix = "SpawnAIAgentDefinition_";
        EachObject([&](UObject* o) {
            if (!o->cls) return false;
            std::string kind = Name(o->cls);
            if (kind != "Class" && kind != "ASClass") return false;
            std::string n = Name(o);
            if (n.compare(0, prefix.size(), prefix) != 0) return false;
            for (UObject* c = Super(o); c; c = Super(c)) if (c == base) { list.push_back(n.substr(prefix.size())); break; }
            return false;
        });
        std::sort(list.begin(), list.end());
        return list;
    }

    // Day speed, each frame while Running (the Cheat Menu's World page tick): the clock has no speed setter, so faster
    // days skip the extra time and slower days keep the clock frozen and move it by the shorter step. A frozen clock is
    // frozen again every second: the game unfreezes it itself after dialogues and cutscenes.
    void DayTick(const std::string& state)
    {
        static DWORD lastTick, lastFreeze;
        DWORD now = GetTickCount();
        double dt = lastTick ? (now - lastTick) / 1000.0 : 0;
        lastTick = now;
        if (state != "Running" || (!g_frozen && g_daySpeed == 1) || dt <= 0 || dt > 1) return;
        UObject* time = GameTime();
        if ((g_frozen || g_daySpeed < 1) && Every(lastFreeze, 1000)) Simple(time, "GameTimeSubsystem", "FreezeTime");
        if (g_frozen) return;
        float base = *(float*)((BYTE*)time + PropOffset(Class("GameTimeSubsystem"), "GameTimeSpeed"));
        if (base <= 0) base = 15;
        Params skip = Fn("GameTimeSubsystem", "SkipTime"); // the duration: seconds as a double
        skip.at<double>(0) = dt * base * (g_daySpeed < 1 ? g_daySpeed : g_daySpeed - 1);
        skip.call(time);
    }

#include "more.inl"

    void MoreRows(std::vector<se::Row>& rows)
    {
        auto add = [&rows](se::Row r) { rows.push_back(std::move(r)); };

        add(Toggle("g1r.breath", "Infinite breath", "Player", "Keeps the breath full under water.", 250,
            [] { Fill("AttributeSet_Oxygen", "Oxygen", "MaxOxygen"); }));
        add(Toggle("g1r.instantpick", "Instant lockpicking", "Player", "Solves the lockpicking game as soon as it opens.", 250, [] {
            Params p = Fn("CheatModeHelper", "OpenLock");
            p.at<UObject*>(0) = World();
            p.call(Cdo(Class("CheatModeHelper")));
        }));
        add(Toggle("g1r.nofall", "No fall damage", "Player", "God mode while the hero falls, until a second after he lands.", 50, [] {
            if (CharBool("IsFalling", Hero())) { if (!g_fallGod) GodFlag(true); g_fallGod = true; g_landedAt = 0; }
            else if (g_fallGod)
            {
                if (!g_landedAt) g_landedAt = GetTickCount();
                else if (GetTickCount() - g_landedAt >= 1000) { g_fallGod = false; GodFlag(g_god); }
            }
        }, [] { if (g_fallGod) { g_fallGod = false; GodFlag(g_god); } }));
        add(Toggle("g1r.ammo", "Infinite ammo", "Player", "Tops arrows and bolts up to 99 when they drop below 50.", 1000, [] {
            Params inv = Fn("GothicCharacter", "GetInventory");
            inv.call(Hero());
            UObject* bag = inv.ret<UObject*>();
            if (!bag) return;
            for (const char* ammo : { "ItAm_Arrow", "ItAm_Bolt" })
            {
                Params count = Fn("InventoryComponent", "CountItemsOfClass");
                count.at<UObject*>(0) = Class(ammo);
                count.call(bag);
                int have = count.at<int32_t>(0xC);
                if (have >= 50) continue;
                Params give = Fn("InventoryComponent", "AddItemOfClass");
                give.at<UObject*>(0) = Class(ammo);
                give.at<int32_t>(8) = 99 - have;
                give.call(bag);
            }
        }));
        add(Toggle("g1r.onehit", "One-hit kills", "Player", "A hostile character within 40 m that has lost health dies.", 500,
            [] { KillHostiles(4000, true); }));

        se::Row jump;
        jump.id = "g1r.jump"; jump.label = "Jump height"; jump.tab = "Player"; jump.kind = se::Number; jump.min = 1; jump.max = 3; jump.def = 1;
        jump.options = { "1x=1", "1.5x=1.5", "2x=2", "3x=3" };
        // shortcut: set once on the current hero; after loading a save pick the value again.
        auto jumpHero = std::make_shared<UObject*>(nullptr);
        auto jumpBase = std::make_shared<float>(0.f);
        auto setJump = [jumpHero, jumpBase](double v) {
            UObject* hero = Hero();
            UObject* move = *(UObject**)((BYTE*)hero + PropOffset(Class("Character"), "CharacterMovement"));
            if (!move) throw std::runtime_error("the hero has no movement component");
            float& z = *(float*)((BYTE*)move + PropOffset(Class("CharacterMovementComponent"), "JumpZVelocity"));
            if (*jumpHero != hero) { *jumpHero = hero; *jumpBase = z; }
            z = *jumpBase * (float)v;
        };
        jump.run = setJump;
        jump.off = [setJump] { if (InGame()) setJump(1); };
        add(jump);

        add(Button("g1r.crimes", "Clear crimes", "Player", "Clear", "Forgives and removes every crime on the hero's record.", [] {
            Params get = Fn("CrimeMemorySubsystem", "Get");
            get.at<UObject*>(0) = World();
            get.call(Cdo(Class("CrimeMemorySubsystem")));
            UObject* crimes = get.ret<UObject*>();
            if (!crimes) throw std::runtime_error("crime memory not found");
            Params all = Fn("CrimeMemorySubsystem", "GetAllCrimesCommitedBy");
            all.at<UObject*>(0) = HeroState();
            all.call(crimes);
            FArray ids = all.at<FArray>(8); // the game's array stays allocated: a few bytes per press
            int n = 0;
            for (int i = 0; i < ids.num && i < 10000; i++)
            {
                int id = ((int32_t*)ids.data)[i];
                for (const char* fn : { "ForgiveCrime", "RemoveCrime" }) { Params c = Fn("CrimeMemorySubsystem", fn); c.at<int32_t>(0) = id; c.call(crimes); }
                n++;
            }
            return n ? std::string("Crimes cleared") : std::string("No crimes on record");
        }));

        se::Row weather;
        weather.id = "g1r.weather"; weather.label = "Weather"; weather.tab = "World"; weather.kind = se::Number; weather.min = 0; weather.max = 4;
        weather.options = { "Sunny=0", "Cloudy=1", "Light rain=2", "Rain=3", "Heavy rain=4" };
        weather.read = []() -> std::optional<double> {
            UObject* ctrl = WeatherController();
            Params p(Function(ctrl->cls, "GetCurrentWeather")); // the Blueprint's own implementation: the base one is an empty event
            p.call(ctrl);
            int cur = p.at<uint8_t>(0);
            for (int i = 0; i < 5; i++) if (EnumValue("EWeather", WEATHERS[i]) == cur) return (double)i;
            return std::nullopt;
        };
        weather.run = [](double v) {
            int i = (int)v;
            if (i < 0 || i > 4) return;
            UObject* ctrl = WeatherController();
            Params p(Function(ctrl->cls, "SetCurrentWeatherImmediate"));
            p.at<uint8_t>(0) = (uint8_t)EnumValue("EWeather", WEATHERS[i]);
            p.call(ctrl);
        };
        add(weather);

        se::Row day;
        day.id = "g1r.dayspeed"; day.label = "Day speed"; day.tab = "World"; day.kind = se::Number; day.min = 0.25; day.max = 128; day.def = 1;
        day.options = { "0.25x=0.25", "0.5x=0.5", "1x=1", "2x=2", "4x=4", "8x=8", "16x=16", "32x=32", "64x=64", "128x=128" };
        day.desc = "How fast the game clock runs; the world keeps its normal speed.";
        day.run = [](double v) {
            bool wasSlow = g_daySpeed < 1;
            g_daySpeed = v;
            if (!g_frozen && wasSlow && v >= 1) Simple(GameTime(), "GameTimeSubsystem", "UnfreezeTime");
        };
        day.off = [] { bool wasSlow = g_daySpeed < 1; g_daySpeed = 1; if (wasSlow && !g_frozen && InGame()) Simple(GameTime(), "GameTimeSubsystem", "UnfreezeTime"); };
        add(day);

        se::Row chapter;
        chapter.id = "g1r.chapter"; chapter.label = "Story chapter"; chapter.tab = "World"; chapter.kind = se::Number; chapter.min = 1; chapter.max = 6;
        chapter.desc = "Through the game's own ChangeChapter. Changes your save's story for good.";
        auto chapterNow = [] { return *(int32_t*)((BYTE*)Story() + PropOffset(Class("GameStory"), "Chapter")); };
        chapter.read = [chapterNow]() -> std::optional<double> { return (double)chapterNow(); };
        chapter.run = [chapterNow](double v) {
            if (chapterNow() == (int)v) return;
            Params p = Fn("GameStory", "ChangeChapter");
            p.at<int32_t>(0) = (int32_t)v;
            p.call(Story());
        };
        add(chapter);

        auto learned = [](const char* cls) {
            Params p = Fn("Module_GAS_GASCharacterStateMixinsStatics", "HasLearnedSkill");
            p.at<UObject*>(0) = HeroState(); p.at<UObject*>(8) = Class(cls); p.at<UObject*>(0x10) = World();
            p.call(Cdo(Class("Module_GAS_GASCharacterStateMixinsStatics")));
            return p.at<bool>(0x18);
        };
        auto learn = [](const char* cls) {
            Params p = Fn("Module_GAS_GASCharacterStateMixinsStatics", "LearnSkillForFree");
            p.at<UObject*>(0) = HeroState(); p.at<UObject*>(8) = Class(cls); p.at<UObject*>(0x10) = World();
            p.call(Cdo(Class("Module_GAS_GASCharacterStateMixinsStatics")));
            return p.at<bool>(0x18);
        };
        se::Row skills;
        skills.id = "g1r.skills"; skills.label = "Skills"; skills.tab = "Skills"; skills.kind = se::List; skills.verbs = { "Learn", "Remove" };
        skills.desc = "Learn is free. A basic level comes before its master level.";
        skills.entries = [learned](const std::string&) {
            std::vector<se::Entry> e;
            for (size_t i = 0; i < std::size(SKILLS); i++)
                e.push_back({ std::to_string(i), std::string(SKILLS[i].label) + (learned(SKILLS[i].cls) ? "  (learned)" : "") });
            return e;
        };
        skills.act = [learn](double verb, const std::string&, const std::string& key) {
            size_t i = se::Index(key, std::size(SKILLS), "pick a skill first");
            if (verb == 1)
            {
                Params p = Fn("AbilitySystemComponent", "RemoveActiveGameplayEffectBySourceEffect");
                p.at<UObject*>(0) = Class(SKILLS[i].cls);
                p.at<int32_t>(0x10) = -1;
                p.call(HeroAsc());
                return std::string("Removed: ") + SKILLS[i].label;
            }
            if (!learn(SKILLS[i].cls)) throw se::InputError(std::string("the game did not teach ") + SKILLS[i].label);
            FreeLearned().insert(i);
            return std::string("Learned: ") + SKILLS[i].label;
        };
        add(skills);
        add(Button("g1r.allskills", "Learn all skills", "Skills", "Learn", "Every skill of the list, for free.", [learned, learn] {
            int n = 0;
            for (size_t i = 0; i < std::size(SKILLS); i++) if (!learned(SKILLS[i].cls) && learn(SKILLS[i].cls)) { n++; FreeLearned().insert(i); }
            return "Learned " + std::to_string(n) + " skills";
        }));
        auto trainLp = std::make_shared<double>(-1);
        add(Toggle("g1r.freetraining", "Free training", "Skills", "Learning points spent at a teacher come straight back.", 500, [trainLp] {
            double lp = Attr("AttributeSet_LevelProgression", "SkillPoints");
            if (*trainLp < 0 || lp > *trainLp) *trainLp = lp;
            else if (lp < *trainLp) SetAttr("AttributeSet_LevelProgression", "SkillPoints", *trainLp);
        }, [trainLp] { *trainLp = -1; }));

        se::Row guild;
        guild.id = "g1r.guild"; guild.label = "Faction"; guild.tab = "Faction"; guild.kind = se::List; guild.verbs = { "Join" };
        guild.desc = "Makes the hero a member of that camp and rank, the way the story does. Changes your save for good.";
        guild.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            for (size_t i = 0; i < std::size(GUILDS); i++) e.push_back({ std::to_string(i), GUILDS[i].label });
            return e;
        };
        guild.act = [](double, const std::string&, const std::string& key) {
            size_t i = se::Index(key, std::size(GUILDS), "pick a faction first");
            Params p = Fn("GothicCharacterState", "SetTrueGuild");
            p.at<UObject*>(0) = Class(GUILDS[i].cls);
            p.call(HeroState());
            return std::string("Faction set: ") + GUILDS[i].label;
        };
        add(guild);

        for (auto [id, label, state] : { std::tuple{ "g1r.quests", "Running quests", "Running" }, std::tuple{ "g1r.failedquests", "Failed quests", "Failed" } })
        {
            se::Row q;
            q.id = id; q.label = label; q.tab = "Quests"; q.kind = se::List; q.verbs = { "Complete", "Restart" };
            q.desc = "Quests by their script name. Changes your save for good.";
            const char* st = state;
            q.entries = [st](const std::string&) { return QuestList(st); };
            q.act = [](double verb, const std::string&, const std::string& key) { return QuestAct(key, verb != 1); };
            add(q);
        }

        se::Row spawn;
        spawn.id = "g1r.spawn"; spawn.label = "Spawn any character (A-Z)"; spawn.tab = "NPCs"; spawn.kind = se::List; spawn.verbs = { "Spawn" };
        spawn.desc = "Six metres in front of the hero, through the game's own spawner.";
        spawn.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            for (auto& c : Creatures()) e.push_back({ c, c });
            return e;
        };
        spawn.act = [](double, const std::string&, const std::string& key) {
            if (key.empty()) throw se::InputError("pick a creature first");
            SpawnCreature(key);
            return "Spawned: " + key;
        };
        add(spawn);
        add(Button("g1r.killhostile", "Kill hostile NPCs (loaded area)", "NPCs", "Kill", "Every loaded character that is an enemy of the hero or hostile towards him.", [] {
            return "Killed " + std::to_string(KillHostiles(1e9f, false));
        }));
    }

    // A switch kept on by calling the command again every second (a loaded save starts without it).
    se::Row Switch(const char* id, const char* label, const char* cls, const char* desc)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = "Player"; r.desc = desc; r.kind = se::Toggle;
        auto last = std::make_shared<DWORD>(0);
        r.run = [cls, last](double) {
            if (DWORD now = GetTickCount(); !*last || now - *last > 1000) { *last = now; Command(cls, { L"1" }); }
        };
        r.off = [cls, last] { *last = 0; if (InGame()) Command(cls, { L"0" }); };
        return r;
    }

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        // The combat config's developer flag, as the Cheat Menu does it: hits still land and can be parried but take no
        // health (Marvin Mode's invulnerable tag makes enemy hits not register at all); health is kept full besides.
        rows.push_back(Toggle("g1r.god", "God mode", "Player", "No damage; enemy hits still land and can be parried.", 250,
            [] { g_god = true; if (!g_fallGod) GodFlag(true); Fill("AttributeSet_Health", "Health", "MaxHealth"); },
            [] { g_god = false; if (!g_fallGod) GodFlag(false); }));
        rows.push_back(Switch("g1r.invisible", "Invisible", "InvisibleCommand", "The game's own Invisible command: NPCs don't notice you."));

        se::Row fly;
        fly.id = "g1r.fly"; fly.label = "Fly"; fly.tab = "Player"; fly.kind = se::Action; fly.verbs = { "Toggle" };
        fly.desc = "The game's own Fly command: free movement through the air, toggled on each press.";
        fly.act = [](double, const std::string&, const std::string&) { Must(Command("FlyCommand", {})); return std::string("Fly toggled"); };
        rows.push_back(fly);
        rows.push_back(Toggle("g1r.hyper", "Fly hyper speed", "Player", "Flying is five times faster.", 100,
            [] { HyperTick(true); }, [] { if (InGame()) HyperTick(false); g_fastHero = nullptr; }));
        rows.push_back(LightRow("g1r.light", "Hero light", "Player", "The hero gives off light without shadows. 0 is off, 10 is brightest.", &g_light, 0, 10, 0));
        rows.push_back(LightRow("g1r.lightradius", "Hero light radius", "Player", "How far the hero light reaches, in metres.", &g_lightRadius, 5, 50, 15));

        se::Row lock;
        lock.id = "g1r.openlock"; lock.label = "Open the lock in front of you"; lock.tab = "World"; lock.kind = se::Action; lock.verbs = { "Open" };
        lock.desc = "The game's own lock opener for the chest or door you are picking.";
        lock.act = [](double, const std::string&, const std::string&) {
            UObject* helper = Class("CheatModeHelper");
            Params p(Function(helper, "OpenLock"));
            p.at<UObject*>(0) = Subsystem();
            p.call(Instance(helper));
            return std::string("Done");
        };
        rows.push_back(lock);

        se::Row give;
        give.id = "g1r.give"; give.label = "Give item"; give.tab = "Items"; give.kind = se::Action; give.verbs = { "Give" };
        give.argsHint = "Item code=code;Amount=n";
        give.desc = "Adds an item to the inventory by its script name, e.g. ItMi_Orenugget.";
        give.act = [](double, const std::string& args, const std::string&) {
            auto f = Fields(args);
            std::string code = f["code"];
            if (code.size() > 1 && code[0] == 'U' && code.compare(0, 3, "UIt") == 0) code.erase(0, 1); // the script files write UItMi_...
            int n = atoi(f["n"].c_str());
            if (code.empty() || n < 1 || n > 10000) throw se::InputError("enter an item code and an amount from 1 to 10000");
            GiveItem(code, n);
            return "Added " + std::to_string(n) + " x " + code;
        };
        rows.push_back(give);

        se::Row tp;
        tp.id = "g1r.teleport"; tp.label = "Teleport to coordinates"; tp.tab = "World"; tp.kind = se::Action; tp.verbs = { "Teleport" };
        tp.argsHint = "X=x;Y=y;Z=z";
        tp.desc = "The game's own TeleportToLocation command: loads the map part, then moves you there.";
        tp.act = [](double, const std::string& args, const std::string&) {
            auto f = Fields(args);
            std::vector<std::wstring> xyz;
            for (const char* k : { "x", "y", "z" })
            {
                char* end = nullptr;
                double v = strtod(f[k].c_str(), &end);
                if (f[k].empty() || *end || v < -1000000 || v > 1000000) throw se::InputError("enter three numbers within 1,000,000");
                xyz.push_back(Wide(f[k]));
            }
            Must(Command("TeleportToLocationCommand", xyz));
            return std::string("Teleporting");
        };
        rows.push_back(tp);

        se::Row places;
        places.id = "g1r.places"; places.label = "Teleport to a place"; places.tab = "World"; places.kind = se::List; places.verbs = { "Travel" };
        places.desc = "Camps, mines and landmarks. Uses the game's own TeleportToLocation command.";
        places.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            for (size_t i = 0; i < std::size(PLACES); i++) e.push_back({ std::to_string(i), PLACES[i].label });
            return e;
        };
        places.act = [](double, const std::string&, const std::string& key) {
            size_t i = se::Index(key, std::size(PLACES), "pick a place first");
            const Place& p = PLACES[i];
            // 100 above the standing point, as the Cheat Menu lifts the hero, so he does not land in the ground
            Must(Command("TeleportToLocationCommand", { std::to_wstring(p.x), std::to_wstring(p.y), std::to_wstring(p.z + 100) }));
            return std::string("Teleporting: ") + p.label;
        };
        rows.push_back(places);

        se::Row items;
        items.id = "g1r.items"; items.label = "All items"; items.tab = "Items"; items.kind = se::List; items.verbs = { "Give 1", "Give 10", "Give 100" };
        items.desc = "Every item the game's own cheat helper lists, with its name in the game's language and its script name.";
        items.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            for (auto& c : ItemCodes()) e.push_back({ c, ItemLabel(c) });
            return e;
        };
        items.act = [](double verb, const std::string&, const std::string& key) {
            if (key.empty()) throw se::InputError("pick an item first");
            int n = verb == 2 ? 100 : verb == 1 ? 10 : 1;
            GiveItem(key, n);
            return "Added " + std::to_string(n) + " x " + key;
        };
        rows.push_back(items);

        se::Row mana;
        mana.id = "g1r.mana"; mana.label = "Infinite mana"; mana.tab = "Player"; mana.kind = se::Toggle;
        mana.desc = "Keeps mana at its maximum.";
        mana.run = [](double) { Fill("AttributeSet_Mana", "Mana", "MaxMana"); };
        rows.push_back(mana);
        rows.push_back(Hold("g1r.picks", "Unbreakable lockpicks", "AttributeSet_Lockpicking", "LockpickDurability", 1000, "Holds the lockpick durability high. Switch it off before saving, or the value stays in the save."));
        rows.push_back(Hold("g1r.pocket", "Sure pickpocketing", "AttributeSet_Pickpocketing", "PickPocketing", 100, "Holds the pickpocketing value high. Switch it off before saving, or the value stays in the save."));

        se::Row heal;
        heal.id = "g1r.heal"; heal.label = "Restore health and mana"; heal.tab = "Player"; heal.kind = se::Action; heal.verbs = { "Restore" };
        heal.act = [](double, const std::string&, const std::string&) {
            Fill("AttributeSet_Health", "Health", "MaxHealth");
            Fill("AttributeSet_Mana", "Mana", "MaxMana");
            return std::string("Health and mana restored");
        };
        rows.push_back(heal);

        auto heroTime = [](double v) {
            g_heroSpeed = v;
            UObject* hero = Hero();
            HeroTime(hero, v * (g_fastHero == hero ? 5 : 1));
        };
        se::Row speed;
        speed.id = "g1r.herospeed"; speed.label = "Hero speed"; speed.tab = "Player"; speed.kind = se::Number; speed.min = 1; speed.max = 3; speed.def = 1;
        speed.options = { "1x=1", "1.5x=1.5", "2x=2", "3x=3" };
        speed.desc = "The hero's own time: walking, climbing and attacks all run faster.";
        speed.run = heroTime;
        speed.off = [heroTime] { g_heroSpeed = 1; if (InGame()) heroTime(1); };
        rows.push_back(speed);

        rows.push_back(Stat("g1r.strength", "Strength", "AttributeSet_Strength", "Strength", 1000, 1));
        rows.push_back(Stat("g1r.dexterity", "Dexterity", "AttributeSet_Dexterity", "Dexterity", 1000, 2));
        rows.push_back(Stat("g1r.maxmana", "Max mana", "AttributeSet_Mana", "MaxMana", 10000, 3, "Mana"));
        rows.push_back(Stat("g1r.maxhealth", "Max health", "AttributeSet_Health", "MaxHealth", 100000, 0, "Health"));
        rows.back().min = 1;
        rows.push_back(Stat("g1r.lp", "Learning points", "AttributeSet_LevelProgression", "SkillPoints", 10000, 0));
        rows.push_back(Stat("g1r.level", "Level", "AttributeSet_LevelProgression", "Level", 1000, 0));

        se::Row xp;
        xp.id = "g1r.xp"; xp.label = "Give experience"; xp.tab = "Stats"; xp.kind = se::Action; xp.verbs = { "Give" }; xp.argsHint = "Amount=n";
        xp.desc = "Through the game's own GiveExperience, so level-ups and learning points follow.";
        xp.act = [](double, const std::string& args, const std::string&) {
            int n = atoi(Fields(args)["n"].c_str());
            if (n < 1 || n > 1000000) throw se::InputError("enter an amount from 1 to 1000000");
            StateCall<int32_t>("GiveExperience", n);
            return "Gave " + std::to_string(n) + " experience";
        };
        rows.push_back(xp);

        se::Row hour;
        hour.id = "g1r.hour"; hour.label = "Time of day (hour)"; hour.tab = "World"; hour.kind = se::Number; hour.min = 0; hour.max = 23;
        hour.read = []() -> std::optional<double> {
            Params p(Function(Class("GameTimeSubsystem"), "GetCurrentClockTime")); // the clock struct starts with the hours (unverified)
            p.call(GameTime());
            return (double)p.at<int32_t>(0);
        };
        hour.run = [](double v) {
            Params p(Function(Class("GameTimeSubsystem"), "SetCurrentClockTime"));
            p.at<int32_t>(0) = (int32_t)v;
            p.call(GameTime());
        };
        rows.push_back(hour);

        se::Row freeze;
        freeze.id = "g1r.freezetime"; freeze.label = "Freeze time"; freeze.tab = "World"; freeze.kind = se::Toggle;
        freeze.desc = "Stops the game clock (the world keeps moving).";
        freeze.run = [](double) { if (!g_frozen) { Simple(GameTime(), "GameTimeSubsystem", "FreezeTime"); g_frozen = true; } };
        freeze.off = [] { if (g_frozen && g_daySpeed >= 1 && InGame()) Simple(GameTime(), "GameTimeSubsystem", "UnfreezeTime"); g_frozen = false; };
        rows.push_back(freeze);

        auto dilate = [](double v) {
            UObject* lib = Class("GameplayStatics");
            Params p(Function(lib, "SetGlobalTimeDilation"));
            p.at<UObject*>(0) = World();
            p.at<float>(8) = (float)v;
            p.call(Cdo(lib));
        };
        se::Row gs;
        gs.id = "g1r.gamespeed"; gs.label = "Game speed"; gs.tab = "World"; gs.kind = se::Number; gs.min = 0.25; gs.max = 4; gs.def = 1;
        gs.options = { "0.25x=0.25", "0.5x=0.5", "1x=1", "2x=2", "4x=4" };
        gs.run = dilate;
        gs.off = [dilate] { if (InGame()) dilate(1); };
        rows.push_back(gs);
        rows.push_back(LightRow("g1r.bright", "Full bright", "World", "Lights everything without shadows, caves too. 0 is off, 10 is brightest.", &g_bright, 0, 10, 0));
        MoreRows(rows);
        RestRows(rows);
        return rows;
    }

    // While a save loads the state can still say Running for a moment, without a hero or a clock ("load a save first"); a
    // step that throws is dropped for the whole session with its rows, so it waits instead (seen 2026-12-31, lights).
    std::function<void(const std::string&)> Waits(void (*step)(const std::string&))
    {
        return [step](const std::string& state) { try { step(state); } catch (const se::InputError&) {} };
    }

    // SeHost hooks this; the ProcessEvent detour below calls it from the game thread.
    __declspec(noinline) void Pump()
    {
        static volatile long pumps;
        InterlockedIncrement(&pumps);
    }

    DWORD g_gameThread;
    DWORD g_lastPump;
    bool g_inPump; // game thread only: the host's own calls come back through the detour

    void __fastcall ProcessEventDetour(UObject* self, UObject* fn, void* params)
    {
        if (!g_inPump && GetCurrentThreadId() == g_gameThread)
            if (DWORD now = GetTickCount(); now - g_lastPump >= 15)
            {
                g_lastPump = now;
                g_inPump = true;
                Pump();
                g_inPump = false;
            }
        g_processEvent(self, fn, params);
    }

    // The thread that owns the game's window: Unreal creates it on the game thread.
    DWORD WindowThread()
    {
        DWORD found = 0;
        EnumWindows([](HWND w, LPARAM out) -> BOOL {
            DWORD pid = 0, tid = GetWindowThreadProcessId(w, &pid);
            wchar_t cls[64] = L"";
            GetClassNameW(w, cls, 64);
            if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || wcscmp(cls, L"UnrealWindow") != 0) return TRUE;
            *(DWORD*)out = tid;
            return FALSE;
        }, (LPARAM)&found);
        return found;
    }

    const se::Refuse REFUSE = { { L"*" }, {} };
    void* ResolveFrame() { return (void*)&Pump; }
}

se::Game G1RMake()
{
    se::Game g;
    g.name = "Gothic 1 Remake";
    g.version = [] { return std::string("build of 2026-11-21"); };
    g.state = State;
    g.rows = MakeRows();
    g.frame = { { "day speed", { "g1r.dayspeed", "g1r.freezetime" }, Waits(DayTick) }, { "marker teleport", { "g1r.markers" }, Waits(GroundTick) },
        { "lights", { "g1r.light", "g1r.lightradius", "g1r.bright" }, Waits(LightTick) } };
    return g;
}

#ifndef SE_TEST
extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool hooked = false; // once hooked the ProcessEvent bytes differ: a second start goes straight to se::Start ("already running")
    if (hooked) return se::Start(pipeName, G1RMake, ResolveFrame, REFUSE);
    std::wstring ver = se::ExeVersion();
    if (!se::VersionAllowed(ver, REFUSE)) { se::Log("refused: exe version " + (ver.empty() ? std::string("(none)") : se::Narrow(ver)) + " is not supported"); return 2; }
    if (auto m = se::BlockedModuleLoaded(se::LoadedModules(), REFUSE)) { se::Log("refused: " + se::Narrow(*m) + " is loaded"); return 2; }
    std::string why = Identity(Base());
    if (!why.empty()) { se::Log("refused: " + why); return 2; }
    if (!(g_gameThread = WindowThread())) { se::Log("refused: the game's window is not up yet"); return 2; }
    if (!se::Detour(Base() + PROCESS_EVENT.rva, (void*)&ProcessEventDetour, (void**)&g_processEvent)) return 2;
    hooked = true;
    se::Log("ProcessEvent detour on, game thread " + std::to_string(g_gameThread));
    return se::Start(pipeName, G1RMake, ResolveFrame, REFUSE);
}
#endif

#ifdef SE_TEST
// A saved position line parsed as the module does it: "x y z<tab>name" back as "x|y|z|name", "" when it is no position.
std::string G1RSpotLine(const std::string& line)
{
    Spot s;
    if (!ParseSpot(line, s)) return "";
    char at[96];
    sprintf_s(at, "%.0f|%.0f|%.0f|", s.x, s.y, s.z);
    return at + s.name;
}
#endif
