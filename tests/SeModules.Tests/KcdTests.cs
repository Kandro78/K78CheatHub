using System.Runtime.InteropServices;
using Xunit;
using static SeModule;

// KCD.Module.dll (x64, SeHost): Lua through CryEngine's script system in KCD1 and KCD2. The game is not loaded here:
// the row table comes from KCD.Module.Test.dll, which builds rows only.
public class KcdTests
{
    static string Out => Path.Combine(Root, @"src\Games\KCD\out\x64");

    // Kinds: 0 Toggle, 2 Action, 3 List. Without a game the module lists both games' rows.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("health", 0, "Player"), ("stamina", 0, "Player"), ("needs", 0, "Player"), ("heal", 2, "Player"), ("money", 2, "Player"),
        ("stats", 2, "Character"), ("skills", 2, "Character"),
        ("skip", 2, "World"), ("hour", 2, "World"),
        ("cure", 2, "Player"), ("wash", 2, "Player"), ("nohit", 0, "Player"), ("reading", 0, "Player"), ("night", 0, "Player"), ("save", 2, "Player"),
        ("spot", 2, "Player"), ("forgive", 2, "Player"), ("reputation", 2, "Player"),
        ("looks", 2, "Character"), ("perks", 2, "Character"), ("packs", 2, "Items"), ("items", 3, "Items"), ("stolen", 2, "Items"), ("trunk", 2, "Items"),
        ("freeze", 0, "World"), ("weather", 2, "World"), ("pos", 2, "World"), ("teleport", 2, "World"), ("savepos", 2, "World"), ("saved", 3, "World"), ("town", 2, "World"),
        ("marker", 2, "World"), ("unlock", 2, "World"), ("traders", 2, "World"),
        ("person", 2, "NPCs"), ("scare", 2, "NPCs"), ("routines", 2, "NPCs"), ("animals", 2, "NPCs"), ("horse", 2, "Companions"), ("dog", 2, "Companions"),
        ("lua", 2, "Debug"),
    };

    [Fact]
    public void Kcd_Rows()
    {
        var rows = Rows(Out, "KCD.Module.Test.dll");
        // the hello's full rows per game: each a part of the both-games table above
        foreach (var (game, n) in new[] { ("Kingdom Come Deliverance", 1), ("Kingdom Come Deliverance II", 2) })
        {
            var cheats = KcdCheats(game, n, Out, "KCD.Module.Test.dll");
            Assert.Subset(rows.Select(r => r.Id).ToHashSet(), cheats.Select(c => c.Id).ToHashSet());
            var weather = Assert.Single(cheats, c => c.Id == "kcd.weather");
            Assert.Equal("World", weather.Group);
            Assert.Equal(Trainer.Core.CheatKind.Action, weather.Kind);
            Assert.Equal(new[] { "Auto", "Rain", "Clear" }, weather.Verbs);
            Assert.DoesNotContain("KCD2 only", weather.Tip);
        }
        Assert.Equal(Expected.Select(e => ("kcd." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern IntPtr luaL_newstate();
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern int luaL_loadbuffer(IntPtr L, byte[] buf, nuint size, string name);
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern IntPtr lua_tolstring(IntPtr L, int index, IntPtr len);
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern void lua_settop(IntPtr L, int index);
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern void luaL_openlibs(IntPtr L);
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern int lua_pcall(IntPtr L, int args, int results, int err);
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern void lua_close(IntPtr L);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int LuaFn(int game, byte[] buf, int n);

    static string[] Chunks(int game)
    {
        var dir = Scratch.Dir("kcdlua-");
        File.Copy(Path.Combine(Out, "KCD.Module.Test.dll"), Path.Combine(dir, "KCD.Module.Test.dll"));
        var fn = Marshal.GetDelegateForFunctionPointer<LuaFn>(NativeLibrary.GetExport(NativeLibrary.Load(Path.Combine(dir, "KCD.Module.Test.dll")), "se_test_lua"));
        var buf = new byte[8 << 20];
        int len = fn(game, buf, buf.Length);
        Assert.True(len > 0, "se_test_lua returned " + len);
        NativeLibrary.Load(Path.GetFullPath(Path.Combine(Root, @"..\KCD1 Mod Sources\CheatMenu\tools\lua51.dll")));
        return System.Text.Encoding.UTF8.GetString(buf, 0, len).Split("\n--K78--\n", StringSplitOptions.RemoveEmptyEntries);
    }

    static void CheckLua(IntPtr L, string chunk, bool run = false)
    {
        var bytes = System.Text.Encoding.UTF8.GetBytes(chunk);
        int rc = luaL_loadbuffer(L, bytes, (nuint)bytes.Length, "k78");
        if (rc == 0 && run) rc = lua_pcall(L, 0, 0, 0);
        Assert.True(rc == 0, rc == 0 ? "" : Marshal.PtrToStringUTF8(lua_tolstring(L, -1, IntPtr.Zero)) + "\n" + chunk[^Math.Min(400, chunk.Length)..]);
        lua_settop(L, 0);
    }

    [Theory]
    [InlineData(1, 30)]
    [InlineData(2, 50)]
    public void Kcd_EveryChunkCompiles(int game, int atLeast)
    {
        var chunks = Chunks(game);
        // switches run without lua.inl: a K.* there is nil in the game (kcd.nohit, 2027-01-01)
        Assert.DoesNotContain(chunks, c => System.Text.RegularExpressions.Regex.IsMatch(c, @"\bK\.\w") && !c.Contains("local K = {}"));
        Assert.True(chunks.Length >= atLeast, chunks.Length + " chunks");
        var L = luaL_newstate();
        try { foreach (var c in chunks) CheckLua(L, c); }
        finally { lua_close(L); }
    }

    [Theory]
    [InlineData(1)]
    [InlineData(2)]
    public void Kcd_CureRemovesTestInvincibilityOnlyInKcd1(int game)
    {
        var cure = Assert.Single(Chunks(game), c => c.Contains("\nreturn K.cure()"));
        var L = luaL_newstate();
        void Run(string code) => CheckLua(L, code, true);
        try
        {
            luaL_openlibs(L);
            Run("""
                invincible = '4add60ab-9015-4e56-9f7a-cb19345d6d49'
                nighthawk = 'fa2ad41e-5701-4fe7-8630-5cee49eb304f'
                hangover = '7e252c71-5e41-472c-ad32-f223a664faab'
                removed = {}
                player = { soul = { RemoveAllBuffsByGuid = function(_, id) removed[id] = true end } }
                System = { ExecuteCommand = function(s) assert(s:match('^k78ret 1'), s) end }
                """);
            Run(cure);
            Run("assert(removed[hangover] and not removed[nighthawk])");
            Run(game == 1 ? "assert(removed[invincible])" : "assert(not removed[invincible])");
        }
        finally { lua_close(L); }
    }

    [Theory]
    [InlineData(1)]
    [InlineData(2)]
    public void Kcd_WashingSpotsTakeTheKnightsSoapOnlyInKcd2(int game)
    {
        var cure = Assert.Single(Chunks(game), c => c.Contains("\nreturn K.cure()"));
        var L = luaL_newstate();
        void Run(string code) => CheckLua(L, code, true);
        try
        {
            luaL_openlibs(L);
            Run("""
                bag = {}
                WaterTubeActionTrigger = { CanWashWithSoap = function(self, user) return user.inventory:FindItem(self.Properties.guidSoap) or false, 'no soap' end }
                spot = setmetatable({ Properties = { guidSoap = 'plain' } }, { __index = WaterTubeActionTrigger })
                trough = setmetatable({ Properties = { guidSoap = '' } }, { __index = WaterTubeActionTrigger })
                player = { inventory = { FindItem = function(_, id) return bag[id] end }, soul = { RemoveAllBuffsByGuid = function() end } }
                System = { ExecuteCommand = function() end }
                """);
            Run(cure); Run("once = WaterTubeActionTrigger.CanWashWithSoap");
            Run(cure); Run("assert(once == WaterTubeActionTrigger.CanWashWithSoap, 'wrapped twice')");
            Run("local ok, why = spot:CanWashWithSoap(player) assert(not ok and why == 'no soap')");
            Run("bag['99733d2b-1e54-40a9-a15b-bb637f1feed5'] = true assert(not trough:CanWashWithSoap(player))");
            Run(game == 2 ? "assert(spot:CanWashWithSoap(player))" : "assert(not spot:CanWashWithSoap(player))");
            Run("bag = { plain = true } assert(spot:CanWashWithSoap(player))");
        }
        finally { lua_close(L); }
    }

    // "Give item" in KCD2 also lists what other mods add: not the game's own items a mod changes, quest items or comments.
    [Fact]
    public void Kcd2_GiveItemListsOtherModsItems()
    {
        Assert.DoesNotContain(Chunks(1), c => c.Contains("local OWN = {"));
        var scan = Assert.Single(Chunks(2), c => c.Contains("local OWN = {"));
        var L = luaL_newstate();
        void Run(string code) => CheckLua(L, code, true);
        try
        {
            luaL_openlibs(L);
            Run("""
                SCANDIR_FILES = 1
                files = {
                  ['Libs/Tables/item/item.xml'] = '<ItemClasses version="8"><Food Id="AA-1" UIName="ui_nm_bread" Name="bread" /></ItemClasses>',
                  ['Libs/Tables/item/item__Other.xml'] = [[<Food Id="aa-1" UIName="ui_nm_bread" Name="bread" />
                    <MeleeWeapon Id="bb-1" UIName="ui_nm_Blade" Name="mod_blade" /> <Helmet Id='bb-2' UIName='ui_nm_none' Name='mod_helmet'/>
                    <Hood Id="cc-1" UIName="ui_nm_hood" Name="hood_red" /> <Hood Id="cc-2" UIName="ui_nm_hood2" Name="hood_blue" />
                    <MiscItem Id="bb-3" UIName="ui_nm_q" Name="q" IsQuestItem="true" /> <!-- <Food Id="bb-4" UIName="ui_nm_x" Name="x" /> -->]],
                  ['Localization/text_ui_items.xml'] = '<Row><Cell>ui_nm_bread</Cell><Cell>Bread</Cell><Cell>Bread</Cell></Row>',
                  ['Localization/text_ui_items__other.xml'] = '<Row><Cell>ui_nm_blade</Cell><Cell>x</Cell><Cell>\t\nTom&apos;s | Blade</Cell></Row><Row><Cell>ui_nm_hood</Cell><Cell>Hood</Cell><Cell>Hood</Cell></Row><Row><Cell>ui_nm_hood2</Cell><Cell>Hood</Cell><Cell>Hood</Cell></Row>' }
                System = {
                  ScanDirectory = function(d) local o = {} for k in pairs(files) do local f = k:match('^' .. d .. '/([^/]+)$') if f then o[#o + 1] = f end end return o end,
                  LoadTextFile = function(p) for k, v in pairs(files) do if k:lower() == p:lower() then return v end end end,
                  ExecuteCommand = function(s) got = s end }
                """);
            Run(scan);
            Run("assert(got == \"k78ret 1bb-1|Tom's   Blade\\nbb-2|mod_helmet\\ncc-1|Hood [hood_red]\\ncc-2|Hood [hood_blue]\", got)");
            Run("files['Libs/Tables/item/item__Other.xml'] = nil");
            Run(scan);
            Run("assert(got == 'k78ret 1', got)");
        }
        finally { lua_close(L); }
    }

    [Fact]
    public void Kcd1_WeatherRestoresTheCurrentQuestAndForgetsThePreviousSave()
    {
        // Use the three actual button chunks, in verb order, in one Lua state.
        var weather = Chunks(1).Where(c => c.Contains("\nreturn K.weather(")).ToArray();
        Assert.Equal(3, weather.Length);
        var L = luaL_newstate();
        void Run(string code) => CheckLua(L, code, true);
        try
        {
            luaL_openlibs(L);
            Run("""
                value, updates = 0.9, 0
                System = {
                  GetCVar = function(k) assert(k == 'wh_env_RainIntensityOverride') return tostring(value) end,
                  SetCVar = function(k,v) assert(k == 'wh_env_RainIntensityOverride') value = v end,
                  ExecuteCommand = function(s) assert(s:match('^k78ret 1'),s) end
                }
                EnvironmentModule = { ForceImmediateWeatherUpdate = function() updates = updates + 1 end }
                UIAction = { RegisterEventSystemListener = function(obj,system,event,method)
                  assert(not loaded and system == 'System' and event == 'OnQuickLoadingComplete')
                  loaded = function() obj[method](obj) end
                end }
                """);
            Run(weather[0]); Run("assert(value == 0.9 and updates == 0)");
            Run(weather[1]); Run("assert(value > 0.99 and value < 1 and updates == 1)");
            Run(weather[1]); Run("assert(updates == 1) value = 1"); // Skalitz takes over
            Run(weather[2]); Run("assert(value == 0)");
            Run(weather[0]); Run("assert(value == 1)");
            Run(weather[2]); Run("value = 0.3"); // quest changes while Clear is active
            Run(weather[2]); Run("assert(value == 0)");
            Run(weather[0]); Run("assert(value == 0.3)");
            Run(weather[2]); Run("loaded()");
            Run(weather[0]); Run("assert(value == -1)");
        }
        finally { lua_close(L); }
    }

    // KCD1: AI.Hostile knows nobody there, and a villager who only dislikes Henry must be left alone.
    [Fact]
    public void Kcd1_ScareHitsEnemiesOnly()
    {
        var scare = Assert.Single(Chunks(1), c => c.Contains("\nreturn K.scare()"));
        var L = luaL_newstate();
        void Run(string code) => CheckLua(L, code, true);
        try
        {
            luaL_openlibs(L);
            Run("""
                local function npc(hates, dislikes, drawn)
                  return { id = {}, actor = {}, hates = hates, human = { IsWeaponDrawn = function() return drawn end },
                    soul = { GetRelationship = function() return dislikes and -1 or 1 end, AddBuff = function(s) s.buffs = (s.buffs or 0) + 1 end } }
                end
                personal, armed, grumpy, friend = npc(true, false, false), npc(false, true, true), npc(false, true, false), npc(false, false, true)
                all = { personal, armed, grumpy, friend }
                player = { id = {}, this = { id = {} }, GetWorldPos = function() return {} end }
                AI = { IsPersonallyHostile = function(id) for _, e in ipairs(all) do if e.id == id then return e.hates end end end }
                System = { GetEntitiesInSphere = function() return all end, ExecuteCommand = function(s) got = s end }
                """);
            Run(scare);
            Run("assert(got == 'k78ret 1Enemies scared: 2.', got)");
            Run("assert(personal.soul.buffs == 2 and armed.soul.buffs == 2 and not grumpy.soul.buffs and not friend.soul.buffs)");
        }
        finally { lua_close(L); }
    }

    [Fact]
    public void Kcd_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "KCD.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    // SeTarget has no WHGame.dll: refused before se::Start, nothing is hooked.
    [Fact]
    public void Kcd_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "KCD.Module.dll", "-> 2");
        Assert.Contains("WHGame.dll is not loaded", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]);
        Assert.False(t.Process.HasExited);
    }
}
