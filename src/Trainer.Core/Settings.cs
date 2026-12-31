using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Json;

namespace Trainer.Core
{
    [DataContract]
    public class GameSettings
    {
        [DataMember] public bool AutoConnect = true;
        [DataMember] public List<string> ActiveToggles = new List<string>();
        [DataMember] public Dictionary<string, string> Hotkeys = new Dictionary<string, string>();
        // Preset name -> the toggle ids it switches on (every other toggle goes off when it is applied).
        [DataMember] public Dictionary<string, List<string>> Presets = new Dictionary<string, List<string>>();
        // Starred row ids shown in the Pinned card at the top of this game's cheat list.
        [DataMember] public List<string> Pinned = new List<string>();

        // Remembered toggles to switch on again for a hello: only ids it lists and not broken. The others stay remembered
        // (a TWW3 battle hello lacks the campaign ids; sending them would toast "unknown or broken cheat").
        public List<string> ToResend(IEnumerable<CheatInfo> hello)
        {
            var ids = new HashSet<string>(hello.Where(c => !c.Broken).Select(c => c.Id));
            return ActiveToggles.Where(ids.Contains).ToList();
        }

        // The serializer skips constructors and initializers; set defaults before it fills fields.
        [OnDeserializing]
        void Defaults(StreamingContext _)
        {
            AutoConnect = true;
            ActiveToggles = new List<string>();
            Hotkeys = new Dictionary<string, string>();
            Presets = new Dictionary<string, List<string>>();
            Pinned = new List<string>();
        }
    }

    [DataContract]
    public class Settings
    {
        [DataMember] public Dictionary<string, GameSettings> Games = new Dictionary<string, GameSettings>();
        // Window left, top, width, height; null until the window was closed once.
        [DataMember] public double[]? Window;
        // The hub's language code (TrainerApp L.cs); null = the Windows display language.
        [DataMember] public string? Language;
        [DataMember] public bool EffectsPaused;
        [DataMember] public string? Theme;
        [DataMember] public string? ThemeMode;
        [DataMember] public List<string>? FavoriteThemes;
        // Short two-tone chime when a toggle turns on or off (clicks, hotkeys, phone remote).
        [DataMember] public bool SoundCues = true;

        [OnDeserializing]
        void Defaults(StreamingContext _)
        {
            Games = new Dictionary<string, GameSettings>();
            SoundCues = true;
        }

        static readonly DataContractJsonSerializer Serializer = new DataContractJsonSerializer(typeof(Settings),
            new DataContractJsonSerializerSettings { UseSimpleDictionaryFormat = true });

        public GameSettings For(string game)
        {
            if (!Games.TryGetValue(game, out var g)) Games[game] = g = new GameSettings();
            return g;
        }

        // A live sync must never treat an unreadable file as an empty profile.
        public static Settings ReadShared(string path)
        {
            try
            {
                using var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
                return (Settings?)Serializer.ReadObject(f) ?? throw new IOException("Empty settings.");
            }
            catch (SerializationException ex) { throw new IOException("Invalid settings.", ex); }
        }

        public static Settings Load(string path)
        {
            if (!File.Exists(path)) return new Settings();
            try
            {
                return ReadShared(path);
            }
            catch (Exception e) when (e is SerializationException or IOException or UnauthorizedAccessException)
            {
                // Keep the broken or unreadable file. An unreadable file must not
                // crash the app at start (before any window can show the error).
                try { File.Copy(path, path + ".bad", true); } catch (Exception c) when (c is IOException or UnauthorizedAccessException) { }
                return new Settings();
            }
        }

        public bool ImportTheme(Settings other)
        {
            if (Theme == other.Theme && ThemeMode == other.ThemeMode && EffectsPaused == other.EffectsPaused
                && (FavoriteThemes ?? new List<string>()).SequenceEqual(other.FavoriteThemes ?? new List<string>())) return false;
            Theme = other.Theme;
            ThemeMode = other.ThemeMode;
            EffectsPaused = other.EffectsPaused;
            FavoriteThemes = other.FavoriteThemes?.ToList();
            return true;
        }

        // Serialize read/modify/replace so a second window cannot restore its stale palette on close.
        public bool SaveShared(string path, Action<Settings>? changeTheme = null)
        {
            using var gate = new System.Threading.Mutex(false, @"Local\K78CheatHub.Settings");
            try { if (!gate.WaitOne(1000)) throw new IOException("Settings busy."); }
            catch (System.Threading.AbandonedMutexException) { /* We now own the mutex. */ }
            try
            {
                var latest = File.Exists(path) ? ReadShared(path) : this;
                if (changeTheme != null)
                {
                    changeTheme(latest);
                    latest.Save(path);
                    ImportTheme(latest);
                    return true;
                }
                bool changed = ImportTheme(latest);
                Save(path);
                return changed;
            }
            finally { gate.ReleaseMutex(); }
        }

        public void Save(string path)
        {
            var tmp = path + ".tmp";
            using (var f = File.Create(tmp)) Serializer.WriteObject(f, this);
            if (File.Exists(path)) File.Replace(tmp, path, null); else File.Move(tmp, path);
        }
    }
}
