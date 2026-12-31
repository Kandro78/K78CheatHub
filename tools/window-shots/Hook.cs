// Loaded into a copy of the hub by run.ps1 (DOTNET_STARTUP_HOOKS): draws its window for given games or checks its texts, then closes it.
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Documents;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Trainer.Core;

internal class StartupHook
{
    public static void Initialize() => new Thread(() =>
    {
        while (Application.Current == null) Thread.Sleep(50);
        Thread.Sleep(1500);
        Application.Current.Dispatcher.BeginInvoke(() => Shots.Run());
    }) { IsBackground = true }.Start();
}

static class Shots
{
    const BindingFlags Any = BindingFlags.NonPublic | BindingFlags.Public | BindingFlags.Instance | BindingFlags.Static;
    static readonly string Out = Environment.GetEnvironmentVariable("SHOT_OUT");
    static Window w;
    static Type L;
    static ListBox games;

    static FieldInfo Field(string name) => w.GetType().GetField(name, Any);
    static object Call(string name, params object[] args) =>
        w.GetType().GetMethods(Any).First(m => m.Name == name && m.GetParameters().Length == args.Length).Invoke(w, args);
    static void Language(string code) => L.GetMethod("Use", Any).Invoke(null, new object[] { code });
    static void Idle() => Dispatcher.CurrentDispatcher.Invoke(() => { }, DispatcherPriority.ApplicationIdle);
    static string Env(string name) => Environment.GetEnvironmentVariable(name) ?? "";

    public static void Run()
    {
        try
        {
            w = Application.Current.MainWindow;
            ((DispatcherTimer)Field("watcher").GetValue(w)).Stop();
            L = w.GetType().Assembly.GetType("TrainerApp.L");
            games = (ListBox)w.FindName("GameList");
            foreach (var code in Env("CHECK").Split(',', StringSplitOptions.RemoveEmptyEntries)) Check(code);
            foreach (var spec in Env("SHOTS").Split(';', StringSplitOptions.RemoveEmptyEntries)) Shot(spec.Split('|'));
        }
        catch (Exception ex) { File.WriteAllText(Path.Combine(Out, "error.txt"), ex.ToString()); }
        Application.Current.Shutdown();
    }

    static void CheckPicker(string original)
    {
        var grid = (UniformGrid)w.FindName("PaletteGrid");
        var mode = (ComboBox)w.FindName("ThemeModes");
        Button At(int i,int j) => (Button)((Grid)grid.Children[i]).Children[j];
        void Click(Button b) => b.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        void CheckAt(int month, int day, int hour, string expected)
        {
            var name = (string)Call("ResolveThemeAt",new DateTime(2027,month,day,hour,0,0));
            if (name != expected) throw new Exception(name + " != " + expected);
        }
        if (grid.Children.Count != 17) throw new Exception("Missing palettes");
        for (int i=0;i<grid.Children.Count;i++)
        {
            var item = At(i,0);
            Click(item);
            CheckAt(1,1,1,(string)item.Content);
        }
        Click(At(4,2));
        Click((Button)w.FindName("ThemeFav"));
        if (grid.Children.Count != 1) throw new Exception("Favorite filter");
        mode.SelectedIndex=1;
        CheckAt(5,1,12,"Venom");
        mode.SelectedIndex=2;
        CheckAt(4,1,6,"Frost");
        CheckAt(4,1,19,"Ember");
        Call("SelectTheme","Sakura");
        mode.SelectedIndex=3;
        CheckAt(10,31,9,"Halloween");
        CheckAt(12,24,1,"Christmas");
        CheckAt(1,1,7,"New Year");
        CheckAt(2,7,9,"Sakura");
        Click(At(0,2));
        Click((Button)w.FindName("ThemeFav"));
        Call("SelectTheme",original);
    }

    // game | on/off | language of the cheat rows | width | height [| initial width [| theme]]
    static void Shot(string[] p)
    {
        Language(p[2]);
        if (p.Length > 6)
        {
            Call("SelectTheme", p[6]);
            Idle();
        }
        (w.Width, w.Height) = (double.Parse(p.Length > 5 ? p[5] : p[3]), double.Parse(p[4]));
        var game = games.Items.Cast<GameEntry>().First(g => g.Name == p[0]);
        games.SelectedItem = game;
        Call("ShowOffline", game);
        var conn = Field("conn");
        if (p[1] == "on")
        {
            conn.SetValue(w, RuntimeHelpers.GetUninitializedObject(conn.FieldType)); // only its being there counts
            Field("connGame").SetValue(w, game);
            var cheats = (CheatInfo[])L.GetMethod("Preview", Any).Invoke(null, new object[] { p[0] });
            foreach (var (c, i) in cheats.Where(c => c.Kind == CheatKind.Toggle).Select((c, i) => (c, i))) c.Value = i % 3 == 0 ? 1 : 0;
            Call("Build", cheats, false, null);
            Call("SetStatus", "Connected (pid 12345). Cheats active.", "Good", false);
        }
        else Call("SetStatus", "Not running.", "Dim", true);
        Idle();
        if (p.Length > 5) { w.Width = double.Parse(p[3]); Idle(); } // rows re-fit to the new width without a rebuild (FitRows)
        if (p.Length > 7)
        {
            Call("OpenThemes",w,new RoutedEventArgs());
            if (p[7] == "test") CheckPicker(p[6]);
            Idle();
        }
        // WPF draws the client area. The window dimensions also include the title bar and frame.
        var area = (FrameworkElement)w.Content;
        var picture = new RenderTargetBitmap((int)(area.ActualWidth * 1.5), (int)(area.ActualHeight * 1.5), 144, 144, PixelFormats.Pbgra32);
        picture.Render(w);
        if (p.Length > 7) Call("CloseThemes",w,new RoutedEventArgs());
        var png = new PngBitmapEncoder();
        png.Frames.Add(BitmapFrame.Create(picture));
        var theme = p.Length > 6 ? " " + p[6] : "";
        using (var f = File.Create(Path.Combine(Out, $"{p[0]} {p[1]} {p[2]} {p[3]}x{p[4]}{(p.Length > 5 ? " from " + p[5] : "")}{theme}.png"))) png.Save(f);
        conn.SetValue(w, null);
    }

    static void Check(string code)
    {
        Language(code);
        var lines = new List<string>();
        foreach (var width in Env("CHECK_WIDTHS").Split(',').Select(double.Parse))
        {
            (w.Width, w.Height) = (width, 1000);
            foreach (GameEntry g in games.Items)
            {
                games.SelectedItem = g;
                Call("ShowOffline", g);
                Idle();
                lines.AddRange(Faults((DependencyObject)w.Content).Select(f => $"{code}\t{width}\t{g.Name}\t{f.fault}\t{f.text}"));
            }
        }
        File.AppendAllLines(Path.Combine(Out, "check.tsv"), lines);
    }

    static IEnumerable<(string fault, string text)> Faults(DependencyObject o)
    {
        for (int i = 0; i < VisualTreeHelper.GetChildrenCount(o); i++)
        {
            var child = VisualTreeHelper.GetChild(o, i);
            if (child is UIElement { IsVisible: false }) continue;
            if (child is TextBlock { ActualWidth: > 0 } t)
            {
                var text = new TextRange(t.ContentStart, t.ContentEnd).Text;
                if (t.TextWrapping != TextWrapping.NoWrap)
                {
                    // Chinese, Japanese and Korean may break anywhere
                    if (text.Split(' ', '-', '/').Any(word => word.All(ch => ch < 0x2E80) && Width(t, word) > t.ActualWidth + 1)) yield return ("word broken", text);
                }
                else if (Width(t, text) > t.ActualWidth + 1 || LayoutInformation.GetLayoutClip(t) != null)
                    yield return (t.TextTrimming == TextTrimming.None ? "cut off" : "shortened with ...", text.Replace("\u200A", ""));
            }
            foreach (var fault in Faults(child)) yield return fault;
        }
    }

    static double Width(TextBlock t, string s)
    {
        TextElement run = t.Inlines.Count > 1 ? t.Inlines.FirstInline : null; // the game title: its own font in a Run
        var face = run == null ? new Typeface(t.FontFamily, t.FontStyle, t.FontWeight, t.FontStretch) : new Typeface(run.FontFamily, run.FontStyle, run.FontWeight, run.FontStretch);
        return new FormattedText(s, CultureInfo.InvariantCulture, FlowDirection.LeftToRight, face, run?.FontSize ?? t.FontSize, Brushes.Black, 1).WidthIncludingTrailingWhitespace;
    }
}
