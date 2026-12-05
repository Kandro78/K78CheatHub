using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using TrainerModule;
using Xunit;

// Only job: K78_CHEAT_TEXTS=1 dumps Terraria's English row texts. No other test builds Cheats.All(): it needs the game's
// assembly with its English localisation (buff and boss names) and the item samples (buff list).
public class CheatTextsTests
{
    [Fact]
    public void Terraria_DumpCheatTexts()
    {
        if (Environment.GetEnvironmentVariable("K78_CHEAT_TEXTS") != "1") return;
        // Own domain: the test host's config redirects Newtonsoft.Json 9-13 to 13, the game ships 10.
        var setup = new AppDomainSetup { ApplicationBase = AppDomain.CurrentDomain.BaseDirectory, DisallowBindingRedirects = true };
        var domain = AppDomain.CreateDomain("terraria-texts", null, setup);
        try { ((TerrariaRows)domain.CreateInstanceAndUnwrap(typeof(TerrariaRows).Assembly.FullName, typeof(TerrariaRows).FullName!)).Dump(); }
        finally { AppDomain.Unload(domain); }
    }
}

public class TerrariaRows : MarshalByRefObject
{
    const string Exe = @"G:\SteamLibrary\steamapps\common\Terraria\Terraria.exe";
    Assembly? terraria;
    readonly Dictionary<string, Assembly> libs = new Dictionary<string, Assembly>();

    public void Dump()
    {
        AppDomain.CurrentDomain.AssemblyResolve += Resolve;
        var t = terraria = Assembly.LoadFrom(Exe);
        Type T(string n) => t.GetType(n, true)!;
        // Main's static fields build paths from Program.SavePath (set by the game's launcher): a scratch folder, never the real one.
        T("Terraria.Program").GetField("SavePath")!.SetValue(null, Directory.CreateDirectory(Path.Combine(AppContext.BaseDirectory, "terraria-save")).FullName);
        var culture = T("Terraria.Localization.GameCulture");
        var english = culture.GetMethod("FromCultureName")!.Invoke(null, new[] { Enum.Parse(culture.GetNestedType("CultureName")!, "English") });
        var lm = T("Terraria.Localization.LanguageManager");
        lm.GetMethod("SetLanguage", new[] { culture })!.Invoke(lm.GetField("Instance")!.GetValue(null), new[] { english });
        T("Terraria.Lang").GetMethod("InitializeLegacyLocalization")!.Invoke(null, null);
        // Set by Main.Initialize in the game; SetDefaults rolls dice.
        var rand = T("Terraria.Main").GetField("rand")!;
        rand.SetValue(null, Activator.CreateInstance(rand.FieldType));
        T("Terraria.Main").GetField("dedServ")!.SetValue(null, true); // as a server: no textures
        var players = (Array)T("Terraria.Main").GetField("player")!.GetValue(null)!;
        players.SetValue(Activator.CreateInstance(T("Terraria.Player")), (int)T("Terraria.Main").GetField("myPlayer")!.GetValue(null)!);
        T("Terraria.ID.ContentSamples").GetMethod("Initialize")!.Invoke(null, null);
        CheatTexts.Dump("Terraria", Cheats.All().Select(c => c.Info));
    }

    // Terraria's own libraries ship as resources of the exe (its Program resolves them the same way).
    Assembly? Resolve(object? s, ResolveEventArgs e)
    {
        var name = new AssemblyName(e.Name).Name;
        if (name == "Terraria") return terraria ??= Assembly.LoadFrom(Exe);
        if (libs.TryGetValue(name, out var done)) return done;
        var res = terraria?.GetManifestResourceNames().FirstOrDefault(r => r.EndsWith("." + name + ".dll"));
        if (res == null) return null;
        using var st = terraria!.GetManifestResourceStream(res)!;
        var ms = new MemoryStream();
        st.CopyTo(ms);
        return libs[name] = Assembly.Load(ms.ToArray());
    }
}
