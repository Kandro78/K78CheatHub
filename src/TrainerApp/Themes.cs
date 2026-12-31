using System.ComponentModel;
using System.Windows.Media;

namespace TrainerApp;

// Shared brushes, including gradients in templates, must update even outside the window's visual tree.
public sealed class Themes : INotifyPropertyChanged
{
    public record Palette(string Name, Color Background, Color Surface, Color Tone, Color Highlight, string Motion);
    static Color Hex(string hex) => (Color)ColorConverter.ConvertFromString(hex);
    public static readonly Palette[] All = {
        new("R'lyeh", Hex("#070e12"), Hex("#112123"), Hex("#72ae99"), Hex("#d9e8a4"), "sea"),
        new("Violet", Hex("#140e20"), Hex("#271936"), Hex("#ab62f3"), Hex("#ffd166"), "rise"),
        new("Ember", Hex("#0b0d12"), Hex("#181c25"), Hex("#ff364a"), Hex("#62e8d5"), "rise"),
        new("Abyss", Hex("#061621"), Hex("#0c2634"), Hex("#20aac3"), Hex("#ff9678"), "bubble"),
        new("Venom", Hex("#091407"), Hex("#142811"), Hex("#65d94a"), Hex("#f472d0"), "bubble"),
        new("Frost", Hex("#081621"), Hex("#112b40"), Hex("#8edfff"), Hex("#ffb878"), "snow"),
        new("Inferno", Hex("#190d06"), Hex("#341a0e"), Hex("#ff7518"), Hex("#55bfff"), "rise"),
        new("Sakura", Hex("#1b0e19"), Hex("#371e30"), Hex("#f58db8"), Hex("#72e8c1"), "petal"),
        new("Midas", Hex("#181207"), Hex("#302510"), Hex("#e9b949"), Hex("#b598ff"), "spark"),
        new("Blood Moon", Hex("#150408"), Hex("#310a16"), Hex("#b51236"), Hex("#d8e1ed"), "rise"),
        new("Eldritch", Hex("#041512"), Hex("#0c2b25"), Hex("#19b88a"), Hex("#f19a91"), "bubble"),
        new("Monochrome", Hex("#101012"), Hex("#252528"), Hex("#d4d4d8"), Hex("#ffffff"), "snow"),
        new("Nebula", Hex("#090b22"), Hex("#191f46"), Hex("#5364ff"), Hex("#ffb38a"), "spark"),
        new("Obsidian", Hex("#000000"), Hex("#101010"), Hex("#55545a"), Hex("#e6cea0"), "spark"),
        new("Halloween", Hex("#130921"), Hex("#30183d"), Hex("#ff862e"), Hex("#adf77b"), "rise"),
        new("Christmas", Hex("#051810"), Hex("#103324"), Hex("#45bb83"), Hex("#ff958c"), "snow"),
        new("New Year", Hex("#090e29"), Hex("#1a244b"), Hex("#85acff"), Hex("#ffda76"), "spark"),
    };
    public static Palette Active { get; private set; } = All[0];
    public static string Current => Active.Name;
    public static Themes Colors { get; } = new();
    public event PropertyChangedEventHandler? PropertyChanged;
    public static void Apply(string? name)
    {
        Active = All.FirstOrDefault(p => p.Name == name) ?? All[0];
        Colors.PropertyChanged?.Invoke(Colors, new PropertyChangedEventArgs(null));
    }

    static Color Mix(Color a, Color b, double weight) => Color.FromRgb(
        (byte)(a.R+(b.R-a.R)*weight), (byte)(a.G+(b.G-a.G)*weight), (byte)(a.B+(b.B-a.B)*weight));

    // Preserve the original three sets of hand-tuned surfaces.
    static Color Pick(string violet, string ember, string abyss,
        [System.Runtime.CompilerServices.CallerMemberName] string role = "")
    {
        if(Current is "Violet" or "Ember" or "Abyss")
            return Hex(Current switch { "Ember" => ember, "Abyss" => abyss, _ => violet });
        var (name, bg, panel, tone, highlight, _) = Active;
        var shade = role switch
        {
            "Base" or "Deep" or "Button" => bg,
            "Accent" or "Halo" or "Haze" or "Clear" or "Tint" => tone,
            "Sky" when name == "R'lyeh" => Hex("#232033"),
            "Edge" when name == "R'lyeh" => Hex("#2e4641"),
            "Sky" => Mix(bg,tone,name=="Obsidian" ? .04 : .17),
            "CardBottom" => Mix(bg,panel,.32),
            "Track" => Mix(panel, System.Windows.Media.Colors.White, .24),
            "Enabled" or "Hover" => Mix(panel,tone,.10),
            "Divider" or "Edge" => Mix(panel,tone,.20),
            "EnabledEnd" or "ButtonEnd" or "Selected" => Mix(panel,tone,.32),
            "EnabledHover" or "HoverEnd" => Mix(panel,tone,.21),
            "ActionLine" => Mix(panel,highlight,.42),
            _ => panel
        };
        return WithAlpha(shade,Hex(violet).A);
    }

    static bool paused;
    public bool MotionEnabled => !paused && System.Windows.SystemParameters.ClientAreaAnimation;
    public static void SetPaused(bool value)
    {
        paused = value;
        Colors.PropertyChanged?.Invoke(Colors, new PropertyChangedEventArgs(nameof(MotionEnabled)));
    }

    public Color Focus => Complement;
    public Color Wait => Mix(Hex("#FFD17C"), Complement, .45);
    public Color Good => Mix(Hex("#72E7A2"), Complement, .24);
    public Color Bad => Mix(Hex("#FF7989"), Complement, .19);
    public Color GoodBg => Mix(Base, Good, .10);
    public Color GoodLine => Mix(Base, Good, .45);
    public Color GoodFg => Mix(Good, System.Windows.Media.Colors.White, .72);
    public Color BadBg => Mix(Base, Bad, .10);
    public Color BadLine => Mix(Base, Bad, .45);
    public Color BadFg => Mix(Bad, System.Windows.Media.Colors.White, .72);
    public Color Text => Active.Motion == "sea" ? Hex("#ebe7d6") : Hex("#F4F4F5");
    public Color Particle => WithAlpha(Complement, 0xB3);
    public Color Dust => WithAlpha(Accent, 0x88);
    public Color SwitchKnob => Active.Name is "Midas" or "Monochrome" or "Frost" or "Venom" or "Sakura" or "Inferno" or "Eldritch" or "Christmas" or "Halloween" or "New Year" ? Base : System.Windows.Media.Colors.White;
    public Color Base => Pick("#140E20", "#000000", "#061621");
    public Color Sky => Pick("#2B1446", "#1A0505", "#063146");
    public Color Halo => Pick("#39AB62F3", "#1FDC2626", "#3520AAC3");
    public Color Haze => Pick("#15AB62F3", "#0DDC2626", "#1420AAC3");
    public Color Clear => Pick("#00AB62F3", "#00DC2626", "#0020AAC3");
    public Color Panel => Pick("#C021142F", "#B3070708", "#C0092131");
    public Color Deep => Pick("#B811091C", "#A6000000", "#B8031119");
    public Color CardTop => Pick("#F2271936", "#F20D0D0E", "#F20C2634");
    public Color CardBottom => Pick("#F2180F25", "#F2000000", "#F2061621");
    public Color Divider => Pick("#39274B", "#1C1C21", "#153A4B");
    public Color Hover => Pick("#2A1D39", "#121215", "#0F3041");
    public Color Enabled => Pick("#311D47", "#1E0A0F", "#0F3949");
    public Color EnabledHover => Pick("#3F2756", "#271015", "#174658");
    public Color HoverEnd => Pick("#42265F", "#2A0D13", "#114D60");
    public Color EnabledEnd => Pick("#502975", "#3A0F18", "#105165");
    public Color Tint => Pick("#28AB62F3", "#1FEF233C", "#2820AAC3");
    public Color Outline => WithAlpha(Complement, 0x99);
    public Color Control => Pick("#271936", "#18181B", "#0C2634");
    public Color Edge => Pick("#48305D", "#27272A", "#1A4354");
    public Color Track => Pick("#514061", "#2A2A31", "#255062");
    public Color Selected => Pick("#4A2968", "#3A0E16", "#13495C");
    private static Color WithAlpha(Color color, byte alpha) => Color.FromArgb(alpha, color.R, color.G, color.B);
    private static Color Complement => Active.Highlight;
    public Color SelectionText => Complement;
    public Color PlayIcon => Complement;
    public Color Marker => Complement;
    public Color Badge => Complement;
    public Color Accent => Pick("#AB62F3", "#EF233C", "#20AAC3");
    public Color Bright => Complement;
    public Color ActionBg => Pick("#30203F", "#22171E", "#102F3D");
    public Color ActionLine => Pick("#805D39", "#39776E", "#905B51");
    public Color ActionFg => Complement;
    public Color ActionHover => WithAlpha(Complement, 0x20);
    public Color ActionOutline => WithAlpha(Complement, 0xCC);
    public Color Button => Pick("#170E23", "#050506", "#061621");
    public Color ButtonEnd => Pick("#562882", "#4A0D16", "#0B596D");
    public Color Rim => WithAlpha(Complement, 0xCC);
}
