using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Json;
using System.Text;

namespace Trainer.Core
{
    // List: entries read from the game on request (app sends "list"); Info: read-only lines, fetched the same way.
    public enum CheatKind { Toggle, Number, Action, List, Info }

    [DataContract]
    public class CheatInfo
    {
        [DataMember] public string Id = "";
        [DataMember] public string Name = "";
        [DataMember] public string Group = "";
        [DataMember] public CheatKind Kind;
        [DataMember] public double Value;
        [DataMember] public double Min;
        [DataMember] public double Max;
        [DataMember] public bool Broken;
        [DataMember] public string? Error;
        // Actions: a pick list ("Label=args") or input fields ("Item ID=itemId;Amount=stack", see ArgFields).
        // Numbers: a pick list ("Label=value") instead of a free number.
        [DataMember] public string[]? Options;
        [DataMember] public string? ArgsHint;
        // Numbers the app may reset; null when there is no safe default (a character's max health).
        [DataMember] public double? Default;
        // Actions and lists: one button per verb; a click sends its index as Value. Null: one button (the app's own verb).
        [DataMember] public string[]? Verbs;
        // Lists: the row whose selected entry is sent as Key when this list is requested.
        [DataMember] public string? ListParent;
        // Longer description for the row's tooltip.
        [DataMember] public string? Tip;
    }

    // Action input fields: hint "Label=key;Label=key" -> one input per field -> args "key=value;key=value".
    public static class ArgFields
    {
        public static (string label, string key)[] Parse(string hint) =>
            hint.Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries)
                .Select(f => f.Split('='))
                .Where(p => p.Length == 2)
                .Select(p => (p[0].Trim(), p[1].Trim()))
                .ToArray();

        public static string Build(string[] keys, string[] values) =>
            string.Join(";", keys.Zip(values, (k, v) => (k, v: v.Trim())).Where(x => x.v.Length > 0).Select(x => x.k + "=" + x.v));
    }

    // Type: hello, state, error, done, paused, set, action, list, hotkeys
    [DataContract]
    public class Message
    {
        [DataMember] public string Type = "";
        [DataMember] public string? Game;
        [DataMember] public string? Version;
        [DataMember] public CheatInfo[]? Cheats;
        [DataMember] public string? CheatId;
        [DataMember] public double Value;
        [DataMember] public string? Text;
        [DataMember] public Dictionary<string, string>? Hotkeys;
        [DataMember] public string[]? Items; // hello: item names, index = item ID; list: entries "key\tlabel"
        [DataMember] public string? Key; // action on a list row / list request: the selected entry (parent's for a request)
    }

    public static class Protocol
    {
        static readonly DataContractJsonSerializer Serializer = new DataContractJsonSerializer(typeof(Message),
            new DataContractJsonSerializerSettings { UseSimpleDictionaryFormat = true });

        public static string PipeName(int pid) => $"TrainerApp-{pid}";

        // The serializer escapes control characters, so the result is one line.
        public static string Encode(Message m)
        {
            using var ms = new MemoryStream();
            Serializer.WriteObject(ms, m);
            return Encoding.UTF8.GetString(ms.ToArray());
        }

        public static Message Decode(string line)
        {
            try
            {
                using var ms = new MemoryStream(Encoding.UTF8.GetBytes(line));
                return (Message?)Serializer.ReadObject(ms) ?? throw new FormatException("empty message");
            }
            catch (SerializationException e) { throw new FormatException(e.Message, e); }
        }
    }
}
