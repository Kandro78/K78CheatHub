using System.Globalization;
using System.IO;
using System.Windows.Data;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace TrainerApp;

// A game's icon for the game list. Steam keeps it as a 32x32 jpg named by a 40-hex hash in
// appcache\librarycache\<appid>\ (checked 2026-11-22 for every Steam game in the list). Ubisoft Connect games take the
// icon of their Start Menu shortcut (a .url with URL=uplay://launch/<id>/0 and an IconFile .ico in the launcher's data
// folder). Null when there is none, and the list then shows the title's first letter.
sealed class SteamIcon : IValueConverter
{
    static readonly Dictionary<int, ImageSource?> Cache = new();
    static readonly string Library = Path.Combine(
        Games.SteamPath ?? @"C:\Program Files (x86)\Steam", "appcache", "librarycache");
    // shortcut: Ubisoft launch ids by process name, as GameEntry has no Ubisoft id; move it there with a second Ubisoft game.
    static readonly Dictionary<string, int> Ubisoft = new() { ["S4_Main"] = 11785 };

    public static HashSet<string> Installed = new(StringComparer.Ordinal);

    public object? Convert(object value, Type targetType, object parameter, CultureInfo culture)
    {
        if (parameter as string == "Installed" && value is Trainer.Core.GameEntry gi)
            return Installed.Contains(gi.Name) ? System.Windows.Visibility.Visible : System.Windows.Visibility.Collapsed;
        if (parameter as string == "Opacity" && value is Trainer.Core.GameEntry go)
            return Installed.Contains(go.Name) ? 1.0 : 0.62;
        if (value is string title) return title.Length > 0 ? title[..1] : "";
        if (value is not Trainer.Core.GameEntry game) return null;
        if (game.SteamAppId == 0)
            return Ubisoft.TryGetValue(game.ProcessName, out var uplay) ? (Cache.TryGetValue(-uplay, out var u) ? u : Cache[-uplay] = UbisoftIcon(uplay)) : null;
        var id = game.SteamAppId;
        if (Cache.TryGetValue(id, out var icon)) return icon;
        try
        {
            var dir = Path.Combine(Library, id.ToString(CultureInfo.InvariantCulture));
            var file = Directory.Exists(dir)
                ? Directory.EnumerateFiles(dir, "*.jpg").FirstOrDefault(f => Path.GetFileNameWithoutExtension(f).Length == 40)
                : null;
            if (file != null)
            {
                var img = new BitmapImage();
                img.BeginInit();
                img.CacheOption = BitmapCacheOption.OnLoad; // read now, so Steam can replace the file
                img.UriSource = new Uri(file);
                img.EndInit();
                img.Freeze();
                icon = img;
            }
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or NotSupportedException) { icon = null; }
        return Cache[id] = icon;
    }

    static ImageSource? UbisoftIcon(int id)
    {
        try
        {
            var menus = new[] { Environment.SpecialFolder.StartMenu, Environment.SpecialFolder.CommonStartMenu }.Select(Environment.GetFolderPath);
            foreach (var url in menus.Where(Directory.Exists).SelectMany(m => Directory.EnumerateFiles(m, "*.url",
                         new EnumerationOptions { RecurseSubdirectories = true, IgnoreInaccessible = true }))) // skips the locked "Programme" alias
            {
                var lines = File.ReadAllLines(url);
                if (!lines.Any(l => l.Trim() == $"URL=uplay://launch/{id}/0")) continue;
                var ico = lines.FirstOrDefault(l => l.StartsWith("IconFile=", StringComparison.Ordinal))?["IconFile=".Length..];
                if (ico == null || !File.Exists(ico)) return null;
                // The .ico holds 16 to 128 px frames; 64 keeps the 20 px chip sharp on high-DPI screens.
                var frames = BitmapDecoder.Create(new Uri(ico), BitmapCreateOptions.None, BitmapCacheOption.OnLoad).Frames;
                var frame = frames.Where(f => f.PixelWidth >= 64).OrderBy(f => f.PixelWidth).FirstOrDefault() ?? frames.OrderByDescending(f => f.PixelWidth).First();
                frame.Freeze();
                return frame;
            }
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or NotSupportedException or FileFormatException) { }
        return null;
    }

    public object ConvertBack(object value, Type targetType, object parameter, CultureInfo culture) => throw new NotSupportedException();
}
