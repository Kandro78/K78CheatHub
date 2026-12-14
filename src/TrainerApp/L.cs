using System.Globalization;
using System.IO;
using System.Text.Json;
using System.Windows;
using System.Windows.Controls;

namespace TrainerApp;

// The hub's own texts in other languages. The English text is the key; Lang\<code>.json (embedded) maps it to the
// language, and a missing entry shows the English. Cheat rows: UseGame and C below. Module messages come from the games' modules and
// stay as they send them. tests\Trainer.Core.Tests\LangTests.cs checks every file against the keys used in the source.
static class L
{
    // Code, the language's own name. English first; the rest in the order of the list.
    public static readonly (string Code, string Name)[] Languages =
    {
        ("en", "English"), ("de", "Deutsch"), ("es", "Español"), ("fr", "Français"), ("it", "Italiano"), ("pl", "Polski"),
        ("pt-BR", "Português (Brasil)"), ("ru", "Русский"), ("tr", "Türkçe"), ("ja", "日本語"), ("ko", "한국어"), ("zh-Hans", "简体中文"),
    };

    public static string Code { get; private set; } = "en";
    static Dictionary<string, string> map = new();

    // null or unknown = the Windows display language, else English.
    public static void Use(string? code)
    {
        var ui = CultureInfo.CurrentUICulture;
        code ??= ui.Name.StartsWith("zh", StringComparison.OrdinalIgnoreCase) ? "zh-Hans" : ui.Name == "pt-BR" || ui.TwoLetterISOLanguageName == "pt" ? "pt-BR" : ui.TwoLetterISOLanguageName;
        Code = Languages.Any(l => l.Code == code) ? code : "en";
        map = new();
        using var s = typeof(L).Assembly.GetManifestResourceStream("TrainerApp.Lang." + Code + ".json");
        if (s != null) map = JsonSerializer.Deserialize<Dictionary<string, string>>(s) ?? map;
    }

    public static string T(string english) => map.TryGetValue(english, out var t) && t.Length > 0 ? t : english;

    // Cheat texts of the connected game (Lang\Cheats\<code>\<game>.json, keyed by the pieces Trainer.Core's CheatText
    // returns). A module that already sends the game's language, or a text with no entry, shows as sent.
    static Dictionary<string, string> cheats = new();

    public static void UseGame(string game)
    {
        cheats = new();
        using var s = typeof(L).Assembly.GetManifestResourceStream("TrainerApp.Cheats." + Code + "\\" + game + ".json");
        if (s != null) cheats = JsonSerializer.Deserialize<Dictionary<string, string>>(s) ?? cheats;
    }

    public static string C(string english) => cheats.TryGetValue(english, out var t) && t.Length > 0 ? t : english;
    public static string F(string english, params object?[] args) => string.Format(CultureInfo.InvariantCulture, T(english), args);

    // Offline row table dumped by tests\CheatTexts.cs for idle preview, hotkey binding, and pinning before launching the game.
    public static Trainer.Core.CheatInfo[] Preview(string game)
    {
        using var s = typeof(L).Assembly.GetManifestResourceStream("TrainerApp.Preview." + game + ".json");
        if (s == null) return Array.Empty<Trainer.Core.CheatInfo>();
        using var r = new StreamReader(s);
        var cheats = Trainer.Core.Protocol.Decode(r.ReadToEnd()).Cheats ?? Array.Empty<Trainer.Core.CheatInfo>();
        foreach (var c in cheats) c.Value = c.Default ?? 0; // the dump has no values: show the game's normal one, not 0
        return cheats;
    }

    // The texts written in the XAML: translated in place once, after InitializeComponent. Letter-spaced headings
    // (hair spaces between the letters) are looked up without the spaces and spaced again.
    public static void Apply(DependencyObject root)
    {
        // only when a translation exists: setting Text replaces the inlines, which would drop a named Run
        if (root is TextBlock tb && tb.Inlines.Count <= 1 && Spaced(tb.Text) is var t && t != tb.Text) tb.Text = t;
        if (root is ContentControl { Content: string c } cc) cc.Content = T(c);
        if (root is FrameworkElement fe)
        {
            if (fe.ToolTip is string tip) fe.ToolTip = T(tip);
            if (fe is TextBox && fe.Tag is string hint) fe.Tag = T(hint);
            if (System.Windows.Automation.AutomationProperties.GetName(fe) is { Length: > 0 } name) System.Windows.Automation.AutomationProperties.SetName(fe, T(name));
        }
        foreach (var child in LogicalTreeHelper.GetChildren(root).OfType<DependencyObject>()) Apply(child);
    }

    static string Spaced(string s) => s.Contains(' ') ? string.Join(" ", T(s.Replace(" ", "")).ToUpperInvariant().ToCharArray()) : T(s);
}
