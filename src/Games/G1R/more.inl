// The rest of the Cheat Menu's pages (2026-12-01): item kinds with the game's own names, skills reset, the NPC-in-view
// actions, camp attitude, teleport to people, map markers and saved positions, achievements. Included by adapter.cpp.
// Struct layouts read from the running game with tools\g1r-probe\g1r_structs.py (build of 2026-11-21).

#include "tables2.inl"

    struct Vec { double x, y, z; };

    std::string Utf8(const wchar_t* w, int n)
    {
        if (!w || n <= 0) return "";
        std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr), '\0');
        WideCharToMultiByte(CP_UTF8, 0, w, n, s.data(), (int)s.size(), nullptr, nullptr);
        return s;
    }

    // An FText (0x10 bytes) as the game shows it, through the engine's own Conv_TextToString. The returned string stays
    // allocated in the game: callers keep what they read (a few kilobytes in all).
    std::string TextOf(const BYTE* text)
    {
        Params p = Fn("KismetTextLibrary", "Conv_TextToString");
        memcpy(&p.at<BYTE>(0), text, 0x10);
        p.call(Cdo(Class("KismetTextLibrary")));
        FString s = p.at<FString>(0x10);
        return s.num > 1 ? Utf8(s.data, s.num - 1) : "";
    }

    // An item's name in the game's language, "" when it has none or is no item.
    std::string ItemName(const std::string& code)
    {
        static std::unordered_map<std::string, std::string> cache;
        if (auto it = cache.find(code); it != cache.end()) return it->second;
        std::string name;
        try
        {
            UObject* cls = Class(code);
            UObject* base = Class("GothicObjectDefinition");
            bool is = false;
            for (UObject* c = cls; c && !is; c = Super(c)) is = c == base;
            if (is) name = TextOf((BYTE*)Cdo(cls) + PropOffset(base, "m_Name"));
        }
        catch (const std::exception&) {}
        if (name.find("MISSING STRING TABLE ENTRY") != std::string::npos) name.clear(); // the game's placeholder for a nameless item
        return cache[code] = name;
    }

    std::string ItemLabel(const std::string& code)
    {
        std::string n = ItemName(code);
        return n.empty() ? code : n + "  [" + code + "]";
    }

    std::vector<std::string> Words(const char* s)
    {
        std::vector<std::string> w;
        for (const char* p = s; *p;)
        {
            const char* e = strchr(p, ' ');
            if (!e) e = p + strlen(p);
            if (e > p) w.emplace_back(p, e);
            p = *e ? e + 1 : e;
        }
        return w;
    }

    // A name's index in the name pool (gameplay tags are names). Pool: current block +8, byte cursor +0xC.
    FName FindName(const char* text)
    {
        static std::unordered_map<std::string, FName> cache;
        if (auto it = cache.find(text); it != cache.end()) return it->second;
        BYTE* pool = Base() + NAME_POOL;
        uint32_t last = *(uint32_t*)(pool + 8), cursor = *(uint32_t*)(pool + 0xC);
        size_t want = strlen(text);
        for (uint32_t b = 0; b <= last && b < 0x2000; b++)
        {
            BYTE* block = *(BYTE**)(pool + 0x10 + (size_t)b * 8);
            uint32_t end = b == last ? cursor : 0x20000;
            for (uint32_t off = 0; block && off + 2 <= end;)
            {
                uint16_t h = *(uint16_t*)(block + off);
                uint32_t len = h >> 6;
                if (!len) break;
                if (!(h & 1) && len == want && _strnicmp((const char*)block + off + 2, text, want) == 0)
                    return cache[text] = FName{ (b << 16) | (off / 2), 0 };
                off += (2 + len * ((h & 1) ? 2 : 1) + 1) & ~1u;
            }
        }
        throw std::runtime_error(std::string("the game has no name ") + text);
    }

    Vec Location(UObject* actor)
    {
        Params p = Fn("Actor", "K2_GetActorLocation");
        p.call(actor);
        return p.at<Vec>(0);
    }

    UObject* StateOf(UObject* character)
    {
        Params p = Fn("GothicCharacter", "BP_GetCharacterState");
        p.call(character);
        return p.ret<UObject*>();
    }

    std::string NameOf(UObject* characterOrState)
    {
        Params p = Fn(IsA(characterOrState, Class("GothicCharacter")) ? "GothicCharacter" : "GothicCharacterState", "GetCharacterUniqueName");
        p.call(characterOrState);
        FName n = p.at<FName>(0);
        return n.number ? Text(n) + "_" + std::to_string(n.number - 1) : Text(n);
    }

    bool Alive(UObject* o, int32_t index)
    {
        auto* a = (ObjectArray*)(Base() + OBJECTS);
        return o && index >= 0 && index < a->num && a->chunks[index / 0x10000][index % 0x10000].object == o;
    }

    // Every character state of the world, loaded or simulated. The game's array stays allocated (some kilobytes a call).
    std::vector<UObject*> AllStates()
    {
        Params p = Fn("CheatModeHelper", "GetAllCharactersStates");
        p.at<UObject*>(0) = World();
        p.call(Cdo(Class("CheatModeHelper")));
        FArray a = p.at<FArray>(0x18);
        std::vector<UObject*> v;
        for (int i = 0; i < a.num && i < 20000; i++) if (UObject* s = ((UObject**)a.data)[i]) v.push_back(s);
        return v;
    }

    // The living (or dead) character nearest the middle of the view, as the Cheat Menu picks it: within 25 m of the
    // camera and 12 degrees of its direction (more for a close one).
    // dead: the nearest dead character's STATE (a killed character's body leaves the loaded-character list within
    // seconds, seen 2026-12-01, while its state stays where it died).
    UObject* InView(bool dead, UObject* skip = nullptr)
    {
        Params cam = Fn("GameplayStatics", "GetPlayerCameraManager");
        cam.at<UObject*>(0) = World();
        cam.call(Cdo(Class("GameplayStatics")));
        UObject* manager = cam.at<UObject*>(0x10);
        if (!manager) return nullptr;
        Params loc = Fn("PlayerCameraManager", "GetCameraLocation"); loc.call(manager);
        Params rot = Fn("PlayerCameraManager", "GetCameraRotation"); rot.call(manager); // pitch, yaw, roll in degrees
        Vec eye = loc.at<Vec>(0);
        const double rad = 3.14159265358979 / 180, pitch = rot.at<double>(0) * rad, yaw = rot.at<double>(8) * rad;
        Vec fwd{ cos(pitch) * cos(yaw), cos(pitch) * sin(yaw), sin(pitch) };
        UObject* hero = Hero();
        UObject* best = nullptr;
        double bestAngle = 180;
        auto isDead = [](UObject* state) {
            Params p = Fn("Module_GAS_GASCharacterStateMixinsStatics", "IsDead");
            p.at<UObject*>(0) = state; p.at<UObject*>(8) = World();
            p.call(Cdo(Class("Module_GAS_GASCharacterStateMixinsStatics")));
            return p.at<bool>(0x10);
        };
        for (UObject* npc : dead ? AllStates() : Actors("GothicCharacter"))
        {
            if (!npc || npc == hero || npc == skip) continue;
            if (dead ? !isDead(npc) : CharBool("IsDead", npc)) continue;
            Vec at = Location(npc);
            Vec to{ at.x - eye.x, at.y - eye.y, at.z - eye.z };
            double d = sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
            if (d < 1 || d > 2500) continue;
            double c = (to.x * fwd.x + to.y * fwd.y + to.z * fwd.z) / d;
            double angle = acos(c < -1 ? -1 : c > 1 ? 1 : c) / rad;
            double allowed = (std::max)(12.0, atan(100 / d) / rad);
            if (angle < allowed && angle < bestAngle) { best = npc; bestAngle = angle; }
        }
        return best;
    }

    UObject* NeedInView(bool dead = false, UObject* skip = nullptr)
    {
        if (UObject* npc = InView(dead, skip)) return npc;
        throw se::InputError(dead ? "no dead NPC in view" : "no NPC in view");
    }

    UObject* AscOf(UObject* actor)
    {
        UObject* lib = Class("GothicGASLibrary");
        Params p(Function(lib, "GetAbilitySystemComponent"));
        p.at<UObject*>(0) = actor;
        p.call(Cdo(lib));
        if (UObject* a = p.ret<UObject*>()) return a;
        throw std::runtime_error("this character has no ability system");
    }

    void FillHealth(UObject* npc)
    {
        UObject* asc = AscOf(npc);
        float max = AttrCallOn(asc, "GetAttributeCurrentValue", "AttributeSet_Health", "MaxHealth", -1).at<float>(0x14);
        if (max > 0) AttrCallOn(asc, "TrySetAttributeBaseValue", "AttributeSet_Health", "Health", max);
    }

    // The game's script helpers between two character states: (state @0, other @8, relationship @0x10, world @0x18).
    int Relation(UObject* state, UObject* other)
    {
        Params p = Fn("Module_GAS_GASCharacterStateMixinsStatics", "GetRelationshipTowards");
        p.at<UObject*>(0) = state; p.at<UObject*>(8) = other; p.at<UObject*>(0x10) = World();
        p.call(Cdo(Class("Module_GAS_GASCharacterStateMixinsStatics")));
        return p.at<uint8_t>(0x18);
    }

    void SetRelation(UObject* state, UObject* other, int relation, const char* fn = "SetRelationshipTowards")
    {
        Params p = Fn("Module_GAS_GASCharacterStateMixinsStatics", fn);
        p.at<UObject*>(0) = state; p.at<UObject*>(8) = other; p.at<uint8_t>(0x10) = (uint8_t)relation; p.at<UObject*>(0x18) = World();
        p.call(Cdo(Class("Module_GAS_GASCharacterStateMixinsStatics")));
    }

    uint64_t GlobalId(UObject* state)
    {
        Params p = Fn("GothicCharacterState", "GetCharacterGlobalId");
        p.call(state);
        return p.at<uint64_t>(0);
    }

    // Camp attitude: while a camp's switch is on, its loaded people and the hero see each other as friends; what they
    // felt before comes back when it goes off. shortcut: a save made while a switch is on keeps the friendship (the
    // Cheat Menu puts it back before a save; the module has no save hook), switch it off before saving.
    struct Before { int camp, theirs, his; };
    std::map<uint64_t, Before> g_before;
    constexpr const char* CAMP_CODES[] = { "OC OM", "NC", "SC" };

    int CampOf(UObject* characterOrState)
    {
        std::string n = NameOf(characterOrState);
        std::string first = n.substr(0, n.find('_'));
        for (int i = 0; i < (int)std::size(CAMP_CODES); i++)
            for (auto& code : Words(CAMP_CODES[i])) if (code == first) return i;
        return -1;
    }

    void CampFriendly(int camp)
    {
        UObject* hero = Hero();
        UObject* heroState = HeroState();
        int fr = EnumValue("ERelationship", "Friend");
        for (UObject* npc : Actors("GothicCharacter"))
        {
            if (!npc || npc == hero || CampOf(npc) != camp) continue;
            UObject* st = StateOf(npc);
            if (!st || Relation(st, heroState) == fr) continue;
            g_before.try_emplace(GlobalId(st), Before{ camp, Relation(st, heroState), Relation(heroState, st) });
            SetRelation(st, heroState, fr);
            SetRelation(heroState, st, fr);
        }
    }

    void CampNormal(int camp)
    {
        if (!InGame()) // left the save: its people are gone, and another save's must not get these values
        {
            for (auto it = g_before.begin(); it != g_before.end();) it = it->second.camp == camp ? g_before.erase(it) : std::next(it);
            return;
        }
        UObject* heroState = HeroState();
        for (UObject* st : AllStates())
        {
            auto it = g_before.find(GlobalId(st));
            if (it == g_before.end() || it->second.camp != camp) continue;
            SetRelation(st, heroState, it->second.theirs);
            SetRelation(heroState, st, it->second.his);
            if (Relation(st, heroState) != it->second.theirs)
            {
                SetRelation(st, heroState, it->second.theirs, "SetRelationshipUntilDefeat");
                SetRelation(heroState, st, it->second.his, "SetRelationshipUntilDefeat");
            }
            g_before.erase(it);
        }
    }

    void SpawnCreature(const std::string& key)
    {
        UObject* def = Class("SpawnAIAgentDefinition_" + key);
        UObject* helper = Class("CheatModeHelper");
        Params at = Fn("CheatModeHelper", "GetPlayerFrontLocationAtDistance");
        at.at<UObject*>(0) = World();
        at.at<float>(8) = 600;
        at.call(Cdo(helper));
        static const wchar_t spawner[] = L"K78CheatHub";
        Params p = Fn("CheatModeHelper", "SpawnNPC");
        p.at<UObject*>(0) = World();
        p.at<FString>(8) = { spawner, (int32_t)std::size(spawner), (int32_t)std::size(spawner) };
        p.at<UObject*>(0x18) = def;
        p.at<UObject*>(0x20) = Class("DailyRoutine_Empty");
        double* t = &p.at<double>(0x30); // FTransform: rotation (x, y, z, w), translation, scale
        t[3] = 1;
        memcpy(t + 4, &at.at<double>(0x10), 3 * sizeof(double));
        t[8] = t[9] = t[10] = 1;
        p.call(Cdo(helper));
    }

    bool MoveActor(UObject* actor, Vec to, double yaw)
    {
        Params p = Fn("Actor", "K2_TeleportTo");
        p.at<Vec>(0) = to;
        p.at<double>(0x20) = yaw; // FRotator: pitch, yaw, roll
        p.call(actor);
        return p.at<bool>(0x30);
    }

    void TeleportHero(Vec to)
    {
        Must(Command("TeleportToLocationCommand", { std::to_wstring(to.x), std::to_wstring(to.y), std::to_wstring(to.z) }));
    }

    // Map markers: the world map's markers are map positions (TMap<FVector2D, FGameplayTag>: 32 bytes an element); the
    // Cheat Menu's straight fit gives the world X and Y, the height comes from a trace once the place has loaded.
    std::vector<std::pair<double, double>> Markers()
    {
        UObject* data = Instance(Class("MapData"));
        if (!data || (data->flags & RF_ClassDefaultObject)) throw se::InputError("load a save first");
        Params p = Fn("MapData", "GetMarkersArrayFromTag");
        p.at<FName>(0) = FindName("Area");
        p.call(data);
        BYTE* map = &p.at<BYTE>(8);
        BYTE* items = *(BYTE**)map;
        int32_t num = *(int32_t*)(map + 8);
        const uint32_t* bits = *(uint32_t**)(map + 0x20) ? *(uint32_t**)(map + 0x20) : (uint32_t*)(map + 0x10);
        std::vector<std::pair<double, double>> v;
        if (!items || num < 0 || num > 1000) return v;
        for (int i = 0; i < num; i++)
        {
            if (!(bits[i / 32] >> (i % 32) & 1)) continue;
            double x = *(double*)(items + (size_t)i * 32), y = *(double*)(items + (size_t)i * 32 + 8);
            if (!(x > -500 && x < 5000 && y > -500 && y < 5000)) throw std::runtime_error("the map markers have another layout");
            v.push_back({ x, y });
        }
        return v;
    }

    float& Gravity(UObject* hero)
    {
        UObject* move = *(UObject**)((BYTE*)hero + PropOffset(Class("Character"), "CharacterMovement"));
        if (!move) throw std::runtime_error("the hero has no movement component");
        return *(float*)((BYTE*)move + PropOffset(Class("CharacterMovementComponent"), "GravityScale"));
    }

    // Fly, as the game's Fly command sets it: CharacterMovement.MovementMode is MOVE_Flying (5).
    bool Flying(UObject* hero)
    {
        UObject* move = *(UObject**)((BYTE*)hero + PropOffset(Class("Character"), "CharacterMovement"));
        return move && *((BYTE*)move + PropOffset(Class("CharacterMovementComponent"), "MovementMode")) == 5;
    }

    // The hero's own time: Hero speed, and five times that while he flies with Fly hyper speed on (as the Cheat Menu).
    double g_heroSpeed = 1;
    UObject* g_fastHero; // the hero who flies at hyper speed now

    void HeroTime(UObject* hero, double v)
    {
        Params p = Fn("GothicCharacter", "SetCustomTimeDilation");
        p.at<float>(0) = (float)v;
        p.call(hero);
    }

    void HyperTick(bool on)
    {
        UObject* hero = Hero();
        bool fast = on && Flying(hero);
        if (fast == (g_fastHero == hero)) return; // only on a change: the game uses the same value for its hit stop
        g_fastHero = fast ? hero : nullptr;
        HeroTime(hero, g_heroSpeed * (fast ? 5 : 1));
    }

    // Hero light and Full bright: the Cheat Menu's lights (PlayerPage.as, WorldPage.as) with its values. The components sit
    // on the hero; a new hero (loaded save, transformation) gets new ones.
    struct Lamp { UObject* light; int32_t index, serial; UObject* hero; };
    Lamp g_heroLamp, g_suns[2];
    double g_light, g_lightRadius = 15, g_bright;

    bool Alive(const Lamp& l)
    {
        auto* a = (ObjectArray*)(Base() + OBJECTS);
        if (!l.light || l.index >= a->num) return false;
        const Item& i = a->chunks[l.index / 0x10000][l.index % 0x10000];
        return i.object == l.light && i.serial == l.serial;
    }

    // A function's parameter by its name.
    template <class T> T& Arg(Params& p, const char* name) { return p.at<T>(PropOffset(p.fn, name)); }

    template <class T> void Set(UObject* o, const char* fn, T value)
    {
        Params p(Function(o->cls, fn));
        p.at<T>(0) = value;
        p.call(o);
    }

    // The game writes a serial number into an object's slot only for a weak pointer to it, so 0 is normal here.
    Lamp MakeLamp(UObject* hero, const char* cls, double height, void (*setup)(UObject*))
    {
        struct alignas(16) Transform { double rotation[4], place[4], scale[4]; } at{ { 0, 0, 0, 1 }, { 0, 0, height, 0 }, { 1, 1, 1, 0 } };
        Params add = Fn("Actor", "AddComponentByClass");
        Arg<UObject*>(add, "Class") = Class(cls);
        Arg<Transform>(add, "RelativeTransform") = at;
        Arg<bool>(add, "bDeferredFinish") = true;
        add.call(hero);
        UObject* light = add.ret<UObject*>();
        if (!light) throw std::runtime_error("the game made no light");
        Set(light, "SetCastShadows", false);
        Set(light, "SetVolumetricScatteringIntensity", 0.f); // else the fog glows
        Set(light, "SetIndirectLightingIntensity", 0.f); // else the game's bounced light glows on for a minute after switching off
        setup(light);
        Params done = Fn("Actor", "FinishAddComponent");
        Arg<UObject*>(done, "Component") = light;
        Arg<Transform>(done, "RelativeTransform") = at;
        done.call(hero);
        auto* a = (ObjectArray*)(Base() + OBJECTS);
        return { light, light->index, a->chunks[light->index / 0x10000][light->index % 0x10000].serial, hero };
    }

    // true: the lamp is there and wants its brightness. Level 0 or another hero puts it out.
    bool Lit(Lamp& l, UObject* hero, double level, const char* cls, double height, void (*setup)(UObject*))
    {
        if (l.light && (level == 0 || l.hero != hero || !Alive(l)))
        {
            if (Alive(l)) Set(l.light, "SetVisibility", false);
            l = {};
        }
        if (level == 0) return false;
        if (!l.light) l = MakeLamp(hero, cls, height, setup);
        return true;
    }

    float Brightness(double level) { return (float)(0.005 * pow(2.25, level - 1)); } // the eye adaptation evens out smaller steps

    void TurnSun(UObject* sun, double pitch, double yaw)
    {
        Params abs = Fn("SceneComponent", "SetAbsolute");
        Arg<bool>(abs, "bNewAbsoluteRotation") = true; // does not turn with the hero
        abs.call(sun);
        Params turn = Fn("SceneComponent", "K2_SetWorldRotation");
        Arg<Vec>(turn, "NewRotation") = { pitch, yaw, 0 };
        turn.call(sun);
    }

    void ApplyLights()
    {
        UObject* hero = Hero();
        if (Lit(g_heroLamp, hero, g_light, "PointLightComponent", 110, [](UObject* light) {
                UObject* lib = Class("KismetSystemLibrary"); // even light, else his head burns out white
                Params p = Fn("KismetSystemLibrary", "SetBoolPropertyByName");
                Arg<UObject*>(p, "Object") = light;
                Arg<FName>(p, "PropertyName") = PropName(light->cls, "bUseInverseSquaredFalloff");
                Arg<bool>(p, "Value") = false;
                p.call(Cdo(lib));
                Set(light, "SetLightFalloffExponent", 2.f);
            }))
        {
            Set(g_heroLamp.light, "SetIntensity", Brightness(g_light));
            Set(g_heroLamp.light, "SetAttenuationRadius", (float)(g_lightRadius * 100));
        }
        for (int i = 0; i < 2; i++) // from opposite sides, so places without any light source can be seen too
            if (Lit(g_suns[i], hero, g_bright, "DirectionalLightComponent", 0, [](UObject* sun) {
                    Set(sun, "SetAtmosphereSunLight", false);         // the sky keeps its time of day
                    Set(sun, "SetForwardShadingPriority", (int32_t)-1); // the game's own sun stays the main one
                }))
            {
                TurnSun(g_suns[i].light, i ? 30 : -60, i ? 210 : 30);
                Set(g_suns[i].light, "SetIntensity", Brightness(g_bright) * (i ? 0.5f : 1.f));
            }
    }

    void LightTick(const std::string& state)
    {
        static DWORD last;
        if (state == "Running" && (g_light > 0 || g_bright > 0) && Every(last, 500)) ApplyLights();
    }

    se::Row LightRow(const char* id, const char* label, const char* tab, const char* desc, double* value, double min, double max, double def)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Number; r.min = min; r.max = max; r.def = def;
        r.read = [value]() -> std::optional<double> { return *value; };
        r.run = [value](double v) { *value = v; ApplyLights(); };
        r.off = [value, def] { *value = def; if (InGame()) ApplyLights(); };
        return r;
    }

    struct Ground { bool on; UObject* hero; Vec at, from; float gravity; DWORD since; };
    Ground g_ground;

    // The marker teleport, each frame: the hero hangs high above the marker without gravity until the ground below has
    // loaded, then stands on it; after 20 s without ground he goes back to where he was.
    void CancelGround()
    {
        if (g_ground.on && InGame() && Hero() == g_ground.hero) Gravity(g_ground.hero) = g_ground.gravity;
        g_ground.on = false;
    }

    void GroundTick(const std::string& state)
    {
        static DWORD last;
        if (!g_ground.on || !Every(last, 250)) return;
        if (state != "Running" || Hero() != g_ground.hero) { CancelGround(); return; }
        UObject* hero = g_ground.hero;
        Vec now = Location(hero);
        bool there = fabs(now.x - g_ground.at.x) < 3000 && fabs(now.y - g_ground.at.y) < 3000;
        bool late = GetTickCount() - g_ground.since > 20000;
        if (there)
        {
            Params t = Fn("KismetSystemLibrary", "LineTraceSingle");
            t.at<UObject*>(0) = World();
            t.at<Vec>(8) = { g_ground.at.x, g_ground.at.y, 31000 };
            t.at<Vec>(0x20) = { g_ground.at.x, g_ground.at.y, -30000 };
            t.at<FArray>(0x40) = { &hero, 1, 1 };
            t.at<bool>(0x150) = true;
            t.call(Cdo(Class("KismetSystemLibrary")));
            if (t.at<bool>(0x178))
            {
                Vec hit = t.at<Vec>(0x58 + 0x28); // FHitResult.ImpactPoint
                for (double lift : { 100.0, 200.0, 50.0, 300.0 })
                    if (MoveActor(hero, { hit.x, hit.y, hit.z + lift }, 0)) break;
                Gravity(hero) = g_ground.gravity;
                g_ground.on = false;
                return;
            }
        }
        if (!late) return;
        Gravity(hero) = g_ground.gravity;
        g_ground.on = false;
        TeleportHero(g_ground.from);
    }

    void ToMarker(double mx, double my)
    {
        UObject* hero = Hero();
        if (!g_ground.on) g_ground.gravity = Gravity(hero) != 0 ? Gravity(hero) : 1;
        g_ground = Ground{ true, hero, { 227583 - 138.39 * mx, -45351 - 131.92 * my, 30000 }, g_ground.on ? g_ground.from : Location(hero), g_ground.gravity, GetTickCount() };
        Gravity(hero) = 0;
        Simple(*(UObject**)((BYTE*)hero + PropOffset(Class("Character"), "CharacterMovement")), "MovementComponent", "StopMovementImmediately");
        TeleportHero(g_ground.at);
    }

    // Saved positions: "x y z<tab>name" a line in G1R.positions.txt beside the module (up to 50).
    struct Spot { double x, y, z; std::string name; };

    bool ParseSpot(const std::string& line, Spot& s)
    {
        int used = 0;
        if (sscanf_s(line.c_str(), "%lf %lf %lf%n", &s.x, &s.y, &s.z, &used) != 3) return false;
        s.name = (size_t)used < line.size() && line[used] == '\t' ? line.substr((size_t)used + 1) : "";
        return true;
    }

    std::wstring SpotFile()
    {
        wchar_t path[MAX_PATH] = L"";
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ParseSpot, &self);
        GetModuleFileNameW(self, path, MAX_PATH);
        std::wstring p = path;
        return p.substr(0, p.find_last_of(L'\\') + 1) + L"G1R.positions.txt";
    }

    std::vector<Spot> Spots()
    {
        std::vector<Spot> v;
        FILE* f = nullptr;
        if (_wfopen_s(&f, SpotFile().c_str(), L"rb") != 0 || !f) return v;
        char line[400];
        while (fgets(line, sizeof line, f))
        {
            std::string l = line;
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            Spot s;
            if (ParseSpot(l, s)) v.push_back(s);
        }
        fclose(f);
        return v;
    }

    void WriteSpots(const std::vector<Spot>& v)
    {
        std::wstring dst = SpotFile(), tmp = dst + L".tmp";
        FILE* f = nullptr;
        if (_wfopen_s(&f, tmp.c_str(), L"wb") != 0 || !f) throw std::runtime_error("could not write G1R.positions.txt");
        for (auto& s : v) fprintf(f, "%.0f %.0f %.0f\t%s\n", s.x, s.y, s.z, s.name.c_str());
        bool ok = fflush(f) == 0;
        if (fclose(f) != 0 || !ok || !MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING))
        {
            DeleteFileW(tmp.c_str());
            throw std::runtime_error("could not write G1R.positions.txt");
        }
    }

    std::string SpotLabel(const Spot& s)
    {
        char at[80];
        sprintf_s(at, "%.0f %.0f %.0f", s.x, s.y, s.z);
        return s.name.empty() ? at : s.name + "  (" + at + ")";
    }

    bool Routine(UObject* state, const char* routine)
    {
        Params p = Fn("Module_GAS_GASCharacterStateMixinsStatics", "HasAssignedDailyRoutine");
        p.at<UObject*>(0) = state; p.at<UObject*>(8) = Class(routine); p.at<UObject*>(0x10) = World();
        p.call(Cdo(Class("Module_GAS_GASCharacterStateMixinsStatics")));
        return p.at<bool>(0x18);
    }

    bool Unlock(const char* id)
    {
        UObject* sub = Instance(Class("GothicAchievementSubsystem"));
        if (!sub || (sub->flags & RF_ClassDefaultObject)) return false;
        std::wstring w = Wide(id);
        Params p = Fn("GothicAchievementSubsystem", "UnlockAchievement");
        p.at<FString>(0) = { w.c_str(), (int32_t)w.size() + 1, (int32_t)w.size() + 1 };
        p.call(sub);
        return true;
    }

    // Skills the hub taught for free in the current hero's loaded save: a reset gives no learning points back for them.
    std::set<size_t>& FreeLearned()
    {
        static UObject* hero = nullptr;
        static std::set<size_t> set;
        UObject* now = InGame() ? Hero() : nullptr;
        if (now != hero) { hero = now; set.clear(); }
        return set;
    }

    void RestRows(std::vector<se::Row>& rows)
    {
        auto add = [&rows](se::Row r) { rows.push_back(std::move(r)); };

        // --- Items: the Cheat Menu's kinds, with the game's own names
        se::Row kinds;
        kinds.id = "g1r.kinds"; kinds.label = "Item kinds"; kinds.tab = "Items"; kinds.kind = se::List; kinds.verbs = { "Give all" };
        kinds.desc = "Pick a kind, then an item in the row below. Give all hands out every item of the kind.";
        kinds.entries = [](const std::string&) {
            std::vector<se::Entry> e{ { "q", "Quick picks" } };
            for (size_t i = 0; i < std::size(ITEM_KINDS); i++) e.push_back({ std::to_string(i), ITEM_KINDS[i].title });
            return e;
        };
        kinds.act = [](double, const std::string&, const std::string& key) {
            size_t i = se::Index(key, std::size(ITEM_KINDS), "pick a kind first (Quick picks has no Give all)");
            const ItemKind& k = ITEM_KINDS[i];
            // no "all" for quest items: some start or skip story steps when they turn up
            if (!k.all) throw se::InputError(std::string(k.title) + ": give these one at a time");
            int given = 0, total = 0;
            for (auto& code : Words(k.codes))
            {
                total++;
                try { GiveItem(code, k.count); given++; } catch (const std::exception&) {}
            }
            return "Added " + std::to_string(given) + " of " + std::to_string(total) + " items";
        };
        add(kinds);

        se::Row kindItems;
        kindItems.id = "g1r.kinditems"; kindItems.label = "Items of the kind"; kindItems.tab = "Items"; kindItems.kind = se::List; kindItems.verbs = { "Give" };
        kindItems.listParent = "g1r.kinds";
        kindItems.entries = [](const std::string& kind) {
            std::vector<se::Entry> e;
            if (kind == "q")
            {
                for (auto& q : QUICK_ITEMS) e.push_back({ std::string(q.code) + " " + std::to_string(q.count), q.label });
                return e;
            }
            char* end = nullptr;
            unsigned long long i = kind.empty() ? 0 : strtoull(kind.c_str(), &end, 10);
            if (kind.empty() || *end || i >= std::size(ITEM_KINDS)) return e;
            for (auto& code : Words(ITEM_KINDS[i].codes))
            {
                std::string label = ItemLabel(code);
                if (ITEM_KINDS[i].count > 1) label += "  x" + std::to_string(ITEM_KINDS[i].count);
                e.push_back({ code + " " + std::to_string(ITEM_KINDS[i].count), label });
            }
            return e;
        };
        kindItems.act = [](double, const std::string&, const std::string& key) {
            auto w = Words(key.c_str());
            if (w.size() != 2) throw se::InputError("pick an item first");
            int n = atoi(w[1].c_str());
            GiveItem(w[0], n);
            return "Added " + std::to_string(n) + " x " + ItemLabel(w[0]);
        };
        add(kindItems);

        // --- Skills: reset
        add(Button("g1r.resetskills", "Reset skills", "Skills", "Reset",
            "Removes every skill and gives the learning points back at the normal price (none for skills the hub taught; ore is not given back).", [] {
            auto has = [](size_t i) {
                Params p = Fn("Module_GAS_GASCharacterStateMixinsStatics", "HasLearnedSkill");
                p.at<UObject*>(0) = HeroState(); p.at<UObject*>(8) = Class(SKILLS[i].cls); p.at<UObject*>(0x10) = World();
                p.call(Cdo(Class("Module_GAS_GASCharacterStateMixinsStatics")));
                return p.at<bool>(0x18);
            };
            auto paid = [](size_t i) {
                if (FreeLearned().count(i)) return 0.0;
                return (double)*(float*)((BYTE*)Cdo(Class(SKILLS[i].cls)) + PropOffset(Class("GameplayEffect_SkillGeneric"), "m_SPCost"));
            };
            const size_t n = std::size(SKILLS);
            std::vector<bool> held(n);
            for (size_t i = 0; i < n; i++) held[i] = has(i);
            int removed = 0;
            double refund = 0;
            UObject* asc = HeroAsc();
            for (size_t i = 0; i < n; i++)
            {
                if (!held[i]) continue;
                Params p = Fn("AbilitySystemComponent", "RemoveActiveGameplayEffectBySourceEffect");
                p.at<UObject*>(0) = Class(SKILLS[i].cls);
                p.at<int32_t>(0x10) = -1;
                p.call(asc);
                if (has(i)) continue;
                removed++;
                refund += paid(i);
                // the lower levels a higher one replaced were learned (and paid) on the way
                for (size_t j = 0; j < i; j++)
                    if (*SKILL_CHAINS[i] && strcmp(SKILL_CHAINS[j], SKILL_CHAINS[i]) == 0 && !held[j]) refund += paid(j);
            }
            FreeLearned().clear();
            if (refund > 0) SetAttr("AttributeSet_LevelProgression", "SkillPoints", BaseAttr("AttributeSet_LevelProgression", "SkillPoints") + refund);
            return "Removed " + std::to_string(removed) + " skills, " + std::to_string((int)refund) + " learning points back";
        }));

        // --- NPCs: the Cheat Menu's creature list
        se::Row creatures;
        creatures.id = "g1r.creatures"; creatures.label = "Spawn creature"; creatures.tab = "NPCs"; creatures.kind = se::List; creatures.verbs = { "Spawn" };
        creatures.desc = "Six metres in front of the hero. The rideable scavenger needs the Riding skill.";
        creatures.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            for (auto& c : CREATURES) e.push_back({ c.cls, c.label });
            return e;
        };
        creatures.act = [](double, const std::string&, const std::string& key) {
            if (key.empty()) throw se::InputError("pick a creature first");
            SpawnCreature(key);
            return "Spawned: " + key;
        };
        add(creatures);

        // --- NPCs: the NPC in view
        se::Row view;
        view.id = "g1r.inview"; view.label = "NPC in view"; view.tab = "NPCs"; view.kind = se::Info;
        view.desc = "The character nearest the middle of your view, within 25 m. The rows below act on it.";
        view.entries = [](const std::string&) {
            UObject* npc = InView(false);
            UObject* dead = npc ? nullptr : InView(true);
            return std::vector<se::Entry>{ { "", npc ? NameOf(npc) : dead ? NameOf(dead) + " (dead)" : "-" } };
        };
        add(view);
        const char* T = "NPCs";
        add(Button("g1r.npcheal", "Heal NPC in view", T, "Heal", "", [] { UObject* n = NeedInView(); FillHealth(n); return "Healed: " + NameOf(n); }));
        add(Button("g1r.npckill", "Kill NPC in view", T, "Kill", "", [] { UObject* n = NeedInView(); Kill(n); return "Killed: " + NameOf(n); }));
        add(Button("g1r.npccontrol", "Control NPC in view", T, "Control", "The game's own debug possession.", [] {
            UObject* n = NeedInView();
            UObject* hero = Hero();
            Params root = Fn("Actor", "K2_GetRootComponent"); root.call(n);
            Params data = Fn("MagicScriptLibrary", "CreateEventData");
            data.at<UObject*>(0) = root.at<UObject*>(0);
            data.call(Cdo(Class("MagicScriptLibrary")));
            FName tag = FindName("Event.Possessed.Debug.Start");
            Params p = Fn("GothicGASLibrary", "SendGameplayEvent");
            p.at<UObject*>(0) = HeroState();
            p.at<FName>(8) = tag;
            memcpy(&p.at<BYTE>(0x10), &data.at<BYTE>(8), 0xB0); // FGameplayEventData: EventTag +0, Instigator +8
            p.at<FName>(0x10) = tag;
            p.at<UObject*>(0x18) = hero;
            p.call(Cdo(Class("GothicGASLibrary")));
            return "Controlling: " + NameOf(n);
        }));
        add(Button("g1r.npcbring", "Bring NPC in view to me", T, "Bring", "", [] {
            UObject* n = NeedInView();
            UObject* hero = Hero();
            Vec at = Location(hero);
            Params f = Fn("Actor", "GetActorForwardVector"); f.call(hero);
            Params r = Fn("Actor", "K2_GetActorRotation"); r.call(hero);
            Vec fwd = f.at<Vec>(0);
            // shortcut: the Cheat Menu also interrupts the NPC's daily routine so it stays a moment; here it may walk off at once
            for (double lift = 0; lift <= 200; lift += 50)
                if (MoveActor(n, { at.x + fwd.x * 150, at.y + fwd.y * 150, at.z + lift }, r.at<double>(8) + 180)) return "Brought: " + NameOf(n);
            throw se::InputError("no free spot in front of you");
        }));
        add(Button("g1r.npcdismiss", "Dismiss NPC in view", T, "Dismiss", "Ends following and party membership.", [] {
            UObject* n = NeedInView();
            UObject* st = StateOf(n);
            if (!st || !IsA(st, Class("GothicNPCState"))) throw se::InputError("no NPC in view");
            // shortcut: Stone's own follow routine needs a story value the module can't read (a script variable without
            // reflection); the Cheat Menu and the Unofficial Patch handle him
            if (Routine(st, "DailyRoutine_OCR_GRD_Stone_219_FollowHero")) throw se::InputError("Stone needs the Cheat Menu mod for this");
            UObject* heroState = HeroState();
            Params in = Fn("GothicCharacterState", "IsInPartyWith");
            in.at<UObject*>(0) = heroState;
            in.call(st);
            bool party = in.at<bool>(8);
            if (!party && !Routine(st, "DailyRoutine_Generic_FollowHero")) throw se::InputError("not following you: " + NameOf(n));
            if (party) { Params out = Fn("GothicCharacterState", "LeavePartyOf"); out.at<UObject*>(0) = heroState; out.call(st); }
            Params def = Fn("GothicNPCState", "AssignDefaultDailyRoutine"); // an empty suffix
            def.call(st);
            return "Stopped following: " + NameOf(n);
        }));
        struct Marked { UObject* npc = nullptr; int32_t index = 0; };
        auto pending = std::make_shared<Marked>();
        add(Button("g1r.npcremove", "Remove NPC in view", T, "Remove", "For good: press twice.", [pending] {
            UObject* n = NeedInView();
            if (pending->npc != n || !Alive(n, pending->index)) { *pending = { n, n->index }; return "Press again to remove " + NameOf(n) + " for good"; }
            *pending = {};
            UObject* st = StateOf(n);
            if (!st || !IsA(st, Class("GothicNPCState"))) throw se::InputError("removing failed");
            std::string name = NameOf(n);
            Simple(st, "GothicNPCState", "RemoveFromWorld");
            return "Removed: " + name;
        }));

        // --- NPCs: attitude
        for (int camp = 0; camp < 3; camp++)
        {
            static const char* const ids[] = { "g1r.campoc", "g1r.campnc", "g1r.campsc" };
            static const char* const labels[] = { "Old Camp is friendly", "New Camp is friendly", "Swamp Camp is friendly" };
            add(Toggle(ids[camp], labels[camp], T, "Its loaded people see the hero as a friend. Switch it off before saving, or the friendship stays in the save.",
                1000, [camp] { CampFriendly(camp); }, [camp] { CampNormal(camp); }));
        }
        add(Button("g1r.befriend", "Make loaded NPCs friendly", T, "Befriend", "Everyone loaded right now, for good.", [] {
            UObject* hero = Hero();
            UObject* heroState = HeroState();
            int fr = EnumValue("ERelationship", "Friend"), n = 0;
            for (UObject* npc : Actors("GothicCharacter"))
            {
                UObject* st = npc && npc != hero ? StateOf(npc) : nullptr;
                if (!st) continue;
                SetRelation(st, heroState, fr);
                SetRelation(heroState, st, fr);
                n++;
            }
            return std::to_string(n) + " loaded NPCs are now friendly";
        }));

        // --- World: teleports
        se::Row people;
        people.id = "g1r.people"; people.label = "Teleport to a person"; people.tab = "World"; people.kind = se::List; people.verbs = { "Travel" };
        people.desc = "Every character of the world by script name, through the game's own TeleportToCharacter command.";
        people.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            UObject* heroState = HeroState();
            for (UObject* st : AllStates())
            {
                if (st == heroState) continue;
                Params p = Fn("GothicCharacterState", "GetCharacterGlobalId");
                p.call(st);
                FName id = p.at<FName>(0);
                std::string key = id.number ? Text(id) + "_" + std::to_string(id.number - 1) : Text(id);
                std::string label = NameOf(st); // the global id (the key) carries a suffix for placed characters
                std::replace(label.begin(), label.end(), '_', ' ');
                e.push_back({ key, label });
            }
            std::sort(e.begin(), e.end(), [](const se::Entry& x, const se::Entry& y) { return x.label < y.label; });
            return e;
        };
        people.act = [](double, const std::string&, const std::string& key) {
            if (key.empty()) throw se::InputError("pick a person first");
            UObject* c = Class("TeleportToCharacterCommand");
            UObject* cmd = Instance(c);
            if (!cmd) throw std::runtime_error("TeleportToCharacterCommand has no object");
            // the command keeps the character of its last run: empty it so it looks this one up
            *(UObject**)((BYTE*)cmd + PropOffset(c, "m_SelectedCharacter")) = nullptr;
            bool ok = Command("TeleportToCharacterCommand", { Wide(key) });
            *(UObject**)((BYTE*)cmd + PropOffset(c, "m_SelectedCharacter")) = nullptr;
            if (!ok) throw se::InputError("that person is not in this world");
            return "Teleporting to " + key;
        };
        add(people);

        se::Row markers;
        markers.id = "g1r.markers"; markers.label = "Teleport to a map marker"; markers.tab = "World"; markers.kind = se::List; markers.verbs = { "Travel" };
        markers.desc = "The markers you set on the world map (not a camp map), newest first. A marker on a roof can put you on the roof.";
        markers.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            auto m = Markers();
            for (size_t i = m.size(); i-- > 0;)
            {
                char key[64], label[96];
                sprintf_s(key, "%.2f %.2f", m[i].first, m[i].second);
                sprintf_s(label, "Marker %d  (%.0f %.0f)", (int)(m.size() - i), 227583 - 138.39 * m[i].first, -45351 - 131.92 * m[i].second);
                e.push_back({ key, label });
            }
            return e;
        };
        markers.act = [](double, const std::string&, const std::string& key) {
            double x = 0, y = 0;
            if (sscanf_s(key.c_str(), "%lf %lf", &x, &y) != 2) throw se::InputError("pick a marker first");
            ToMarker(x, y);
            return std::string("Teleporting to the marker");
        };
        markers.off = CancelGround;
        add(markers);

        se::Row save;
        save.id = "g1r.savepos"; save.label = "Save current position"; save.tab = "World"; save.kind = se::Action; save.verbs = { "Save" };
        save.argsHint = "Name=name";
        save.desc = "Up to 50 positions, kept in G1R.positions.txt beside the hub's Gothic module.";
        save.act = [](double, const std::string& args, const std::string&) {
            auto v = Spots();
            if (v.size() >= 50) throw se::InputError("all 50 slots are used: delete one first");
            Vec at = Location(Hero());
            std::string name = Fields(args)["name"].substr(0, 40);
            for (char& c : name) if (c == '\t' || c == '\r' || c == '\n') c = ' ';
            v.push_back({ at.x, at.y, at.z, name });
            WriteSpots(v);
            return "Saved: " + SpotLabel(v.back());
        };
        add(save);

        se::Row saved;
        saved.id = "g1r.saved"; saved.label = "Saved positions"; saved.tab = "World"; saved.kind = se::List; saved.verbs = { "Travel", "Delete" };
        saved.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            auto v = Spots();
            for (size_t i = 0; i < v.size(); i++) e.push_back({ std::to_string(i), SpotLabel(v[i]) });
            return e;
        };
        saved.act = [](double verb, const std::string&, const std::string& key) {
            auto v = Spots();
            size_t i = se::Index(key, v.size(), "pick a saved position first");
            std::string label = SpotLabel(v[i]);
            if (verb == 1) { v.erase(v.begin() + (ptrdiff_t)i); WriteSpots(v); return "Deleted: " + label; }
            TeleportHero({ v[i].x, v[i].y, v[i].z });
            return "Teleporting: " + label;
        };
        add(saved);

#ifdef G1R_PROBE
        // test builds only: a marker on the world map at a map position, so the marker teleport can be run in a save without one
        se::Row probe;
        probe.id = "g1r.probemarker"; probe.label = "Probe: add map marker"; probe.tab = "World"; probe.kind = se::Action; probe.verbs = { "Add" };
        probe.argsHint = "X=x;Y=y";
        probe.act = [](double, const std::string& args, const std::string&) {
            auto f = Fields(args);
            UObject* data = Instance(Class("MapData"));
            Params p = Fn("MapData", "AddMarkerToMap");
            p.at<FName>(0) = FindName("Area");
            p.at<double>(8) = atof(f["x"].c_str()); p.at<double>(0x10) = atof(f["y"].c_str());
            p.call(data);
            return std::string(p.at<bool>(0x20) ? "marker added" : "the game refused the marker");
        };
        add(probe);
#endif

#ifdef G1R_PROBE
        // test builds only: turn the camera to a loaded character by name part, so "NPC in view" picks it
        se::Row look;
        look.id = "g1r.probelook"; look.label = "Probe: look at"; look.tab = "NPCs"; look.kind = se::Action; look.verbs = { "Look" };
        look.argsHint = "Name=name";
        look.act = [](double, const std::string& args, const std::string&) {
            std::string part = Fields(args)["name"];
            UObject* hero = Hero();
            for (UObject* c : Actors("GothicCharacter"))
            {
                if (!c || c == hero || NameOf(c).find(part) == std::string::npos) continue;
                Params cam = Fn("GameplayStatics", "GetPlayerCameraManager");
                cam.at<UObject*>(0) = World();
                cam.call(Cdo(Class("GameplayStatics")));
                Params loc = Fn("PlayerCameraManager", "GetCameraLocation"); loc.call(cam.at<UObject*>(0x10));
                Vec eye = loc.at<Vec>(0), at = Location(c);
                Vec to{ at.x - eye.x, at.y - eye.y, at.z - eye.z };
                const double deg = 180 / 3.14159265358979;
                Params pc = Fn("GameplayStatics", "GetPlayerController");
                pc.at<UObject*>(0) = World();
                pc.call(Cdo(Class("GameplayStatics")));
                Params set = Fn("Controller", "SetControlRotation");
                set.at<double>(0) = atan2(to.z, sqrt(to.x * to.x + to.y * to.y)) * deg;
                set.at<double>(8) = atan2(to.y, to.x) * deg;
                set.call(pc.at<UObject*>(0x10));
                return "looking at " + NameOf(c) + (CharBool("IsDead", c) ? " (dead)" : "") + ", hp " + std::to_string((int)CharFloat("GetHealthAttribute", c));
            }
            throw se::InputError("not loaded: " + part);
        };
        add(look);
        // test builds only: how a loaded character and the hero see each other (ERelationship numbers)
        se::Row rel;
        rel.id = "g1r.proberel"; rel.label = "Probe: relation"; rel.tab = "NPCs"; rel.kind = se::Action; rel.verbs = { "Read" };
        rel.argsHint = "Name=name";
        rel.act = [](double, const std::string& args, const std::string&) {
            std::string part = Fields(args)["name"];
            UObject* hero = Hero();
            for (UObject* c : Actors("GothicCharacter"))
                if (c && c != hero && NameOf(c).find(part) != std::string::npos)
                    return NameOf(c) + ": towards the hero " + std::to_string(Relation(StateOf(c), HeroState())) + ", the hero towards him " + std::to_string(Relation(HeroState(), StateOf(c)));
            throw se::InputError("not loaded: " + part);
        };
        add(rel);
#endif

        // --- Achievements
        se::Row ach;
        ach.id = "g1r.achievements"; ach.label = "Achievements"; ach.tab = "Achievements"; ach.kind = se::List; ach.verbs = { "Unlock" };
        ach.desc = "Unlocks are permanent on your Steam account; the hub cannot lock them again.";
        ach.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            for (auto& a : ACHIEVEMENTS) e.push_back({ a.cls, a.label });
            return e;
        };
        ach.act = [](double, const std::string&, const std::string& key) {
            for (auto& a : ACHIEVEMENTS)
                if (key == a.cls) { if (!Unlock(a.cls)) throw se::InputError("load a save first"); return std::string("Unlock sent: ") + a.label; }
            throw se::InputError("pick an achievement first");
        };
        add(ach);
        auto armed = std::make_shared<DWORD>(0);
        add(Button("g1r.allachievements", "Unlock ALL achievements", "Achievements", "Unlock all", "Permanent on your Steam account: press twice within 5 seconds.", [armed] {
            DWORD now = GetTickCount();
            if (!*armed || now - *armed > 5000) { *armed = now ? now : 1; return std::string("Permanent on your account. Press again to confirm"); }
            *armed = 0;
            int sent = 0;
            for (auto& a : ACHIEVEMENTS) if (Unlock(a.cls)) sent++;
            return "Unlock sent for " + std::to_string(sent) + " of " + std::to_string(std::size(ACHIEVEMENTS)) + " achievements";
        }));
    }
