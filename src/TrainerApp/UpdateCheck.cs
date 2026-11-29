using System.Net.Http;
using System.Text.Json;

namespace TrainerApp;

// Asks GitHub once per start whether a newer public release exists. Any failure (offline, rate limit) means "no news".
public static class UpdateCheck
{
    public const string LatestApi = "https://api.github.com/repos/Kandro78/K78CheatHub/releases/latest";

    // "v1.0.5" against "1.0.4": true only when the tag parses and is higher.
    public static bool IsNewer(string? tag, string current) =>
        Version.TryParse(tag?.TrimStart('v', 'V'), out var t) && Version.TryParse(current, out var c) && t > c;

    // The newer release's tag and page, or null.
    public static async Task<(string Tag, string Url)?> NewerAsync(string current)
    {
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(10) };
            http.DefaultRequestHeaders.UserAgent.ParseAdd("K78CheatHub/" + current); // GitHub refuses requests without one
            using var doc = JsonDocument.Parse(await http.GetStringAsync(LatestApi));
            var tag = doc.RootElement.GetProperty("tag_name").GetString();
            var url = doc.RootElement.GetProperty("html_url").GetString();
            return IsNewer(tag, current) && url != null && url.StartsWith("https://github.com/Kandro78/") ? (tag!, url) : null;
        }
        catch { return null; }
    }
}
