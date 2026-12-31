using System.IO;
using Trainer.Core;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Threading;

namespace TrainerApp;

public partial class MainWindow
{
    readonly DispatcherTimer themeClock = new() { Interval = TimeSpan.FromSeconds(1) };
    readonly string[] modes = { "manual", "random", "clock", "season" };
    string? visitTheme;
    bool favoritesOnly, syncing;
    List<string> Favorites => settings.FavoriteThemes ??= new();
    string ResolveTheme() => ResolveThemeAt(DateTime.Now);
    string ResolveThemeAt(DateTime now)
    {
        var date = now.Month * 100 + now.Day;
        switch (settings.ThemeMode)
        {
            case "random":
                var pool = Themes.All.Where(p => Favorites.Contains(p.Name)).ToArray();
                if (pool.Length == 0) pool = Themes.All;
                if (pool.Any(p => p.Name == visitTheme)) return visitTheme!;
                return visitTheme = pool[Random.Shared.Next(pool.Length)].Name;
            case "clock":
                return now.Hour switch { <6 => "Nebula", <12 => "Frost", <18 => "Abyss", <22 => "Ember", _ => "Violet" };
            case "season":
                if (date is >=1020 and <=1031) return "Halloween";
                if (date is >=1215 and <=1226) return "Christmas";
                if (date >=1227 || date <=103) return "New Year";
                break;
        }
        return Themes.All.FirstOrDefault(p => p.Name == settings.Theme)?.Name ?? Themes.All[0].Name;
    }

    DateTime themeStamp;
    void ChangeTheme(Action<Settings> edit)
    {
        try { settings.SaveShared(SettingsPath, edit); }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        { Note(L.T("Settings not saved:") + " " + ex.Message); }
        RefreshTheme();
    }

    void ToggleEffects(object sender, RoutedEventArgs e) =>
        ChangeTheme(s => s.EffectsPaused = !s.EffectsPaused);

    void MotionChanged(object? sender, System.ComponentModel.PropertyChangedEventArgs e)
    {
        if (e.PropertyName == nameof(SystemParameters.ClientAreaAnimation)) RefreshTheme();
    }

    void InitThemePicker()
    {
        ThemeModes.ItemsSource = new[] { L.T("Manual"), L.T("Random on launch"), L.T("Time of day"), L.T("Seasonal") };
        ThemeModes.SelectionChanged += (_,_) =>
        {
            if (syncing || ThemeModes.SelectedIndex < 0) return;
            visitTheme = null;
            ChangeTheme(s => s.ThemeMode = modes[ThemeModes.SelectedIndex]);
        };
        themeClock.Tick += (_,_) =>
        {
            try
            {
                var stamp = File.GetLastWriteTimeUtc(SettingsPath);
                if (stamp != themeStamp && File.Exists(SettingsPath))
                {
                    if (settings.ImportTheme(Settings.ReadShared(SettingsPath))) RefreshTheme();
                    themeStamp = stamp;
                }
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { return; }
            if ((settings.ThemeMode is "clock" or "season") && Themes.Current != ResolveTheme()) RefreshTheme();
        };
        themeClock.Start();
        SystemParameters.StaticPropertyChanged += MotionChanged;
        Closed += (_,_) => { themeClock.Stop(); SystemParameters.StaticPropertyChanged -= MotionChanged; };
        PreviewKeyDown += (_,e) =>
        {
            if (ThemeOverlay.IsVisible && e.Key == Key.Escape && !ThemeModes.IsDropDownOpen)
            {
                CloseThemes(this,e);
                e.Handled = true;
            }
        };
        RefreshTheme();
    }

    void SelectTheme(string name)
    {
        if (!Themes.All.Any(p => p.Name == name)) throw new ArgumentException(nameof(name));
        ChangeTheme(s => { s.ThemeMode = "manual"; s.Theme = name; });
    }

    void RefreshTheme()
    {
        Themes.SetPaused(settings.EffectsPaused);
        EffectsToggle.IsEnabled = SystemParameters.ClientAreaAnimation;
        EffectsToggle.Content = Themes.Colors.MotionEnabled ? L.T("Pause effects") : L.T("Play effects");
        string name = ResolveTheme();
        if (Themes.Current != name)
        {
            Themes.Apply(name);
            if (Themes.Colors.MotionEnabled)
            {
                var fade = new DoubleAnimation(.68,1,TimeSpan.FromMilliseconds(270)) { FillBehavior = FillBehavior.Stop };
                AppContent.BeginAnimation(OpacityProperty,fade);
                ThemeOverlay.BeginAnimation(OpacityProperty,fade);
            }
        }
        Sea.InvalidateVisual();
        SeaPreview.InvalidateVisual();
        ThemeList.Content = L.T("Theme") + " · " + name;
        ThemeList.Foreground = (Brush)FindResource("Marker");
        syncing = true;
        ThemeModes.SelectedIndex = Math.Max(0,Array.IndexOf(modes,settings.ThemeMode));
        syncing = false;
        ModeHint.Text = settings.ThemeMode switch {
            "clock" => "00 Nebula · 06 Frost · 12 Abyss · 18 Ember · 22 Violet",
            "season" => "Halloween 10/20-10/31 · Christmas 12/15-12/26 · New Year 12/27-01/03",
            "random" => L.T("Favorites first. Without favorites, all themes."),
            _ => L.T("Star a theme to add it to your favorites.")
        };
        if (ThemeOverlay.Visibility == Visibility.Visible) DrawThemes();
    }

    void OpenThemes(object sender, RoutedEventArgs e)
    {
        favoritesOnly = false;
        AppContent.IsEnabled = false;
        ThemeOverlay.Visibility = Visibility.Visible;
        DrawThemes();
        ThemeDone.Focus();
    }
    void CloseThemes(object sender, RoutedEventArgs e)
    {
        ThemeOverlay.Visibility = Visibility.Collapsed;
        AppContent.IsEnabled = true;
        ThemeList.Focus();
    }
    void FilterThemes(object sender, RoutedEventArgs e)
    {
        favoritesOnly = !favoritesOnly;
        DrawThemes();
    }
    void DrawThemes()
    {
        ThemeFav.Content = favoritesOnly ? L.T("All themes") : "★ " + L.T("Favorites");
        PaletteGrid.Children.Clear();
        foreach (var p in Themes.All)
        {
            bool fav = Favorites.Contains(p.Name);
            if (favoritesOnly && !fav) continue;
            var grid = new Grid { Margin = new Thickness(3), Height = 84 };
            var fill = new LinearGradientBrush(p.Tone,p.Background,65);
            fill.GradientStops.Insert(1,new GradientStop(p.Surface,.65));
            var btn = new Button { Content = p.Name, Background = fill, ToolTip = p.Name,
                Foreground = new SolidColorBrush(Colors.White), Padding = new Thickness(3),
                Height = 84, VerticalContentAlignment = VerticalAlignment.Bottom,
                BorderThickness = new Thickness(p.Name == Themes.Current ? 2 : 1),
                BorderBrush = (Brush)FindResource(p.Name == Themes.Current ? "Marker" : "GlassLine") };
            btn.Click += (_,_) => SelectTheme(p.Name);
            grid.Children.Add(btn);
            grid.Children.Add(new Border { Background = new SolidColorBrush(p.Highlight), Width = 22, Height = 6,
                CornerRadius = new CornerRadius(3), Margin = new Thickness(14,15,0,0), IsHitTestVisible = false,
                HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top });
            var star = new Button { Content = fav ? "★" : "☆", FontSize = 17, Height = 32, Width = 32,
                Padding = new Thickness(0), Margin = new Thickness(3), HorizontalAlignment = HorizontalAlignment.Right,
                VerticalAlignment = VerticalAlignment.Top, Foreground = new SolidColorBrush(fav ? p.Highlight : Colors.White) };
            AutomationProperties.SetName(star,L.T("Favorites") + " " + p.Name);
            star.Click += (_,_) =>
            {
                ChangeTheme(s =>
                {
                    var stars = s.FavoriteThemes ??= new();
                    if (!stars.Remove(p.Name)) stars.Add(p.Name);
                });
            };
            grid.Children.Add(star);
            PaletteGrid.Children.Add(grid);
        }
        if (PaletteGrid.Children.Count == 0)
            PaletteGrid.Children.Add(new TextBlock { Text = L.T("Star a theme to add it to your favorites."), TextWrapping = TextWrapping.Wrap });
    }
}
