using System;
using System.Collections.Generic;
using System.Linq;
using HarmonyLib;
using Trainer.Core;

namespace TrainerModule
{
    internal sealed class Row : ICheat, IListSource
    {
        public CheatInfo Info { get; }
        public string Tip { get; set; } = "";
        public Func<double, string?, string?, string?>? Run { get; set; }
        public Action? Stop { get; set; }
        public Func<double?>? ReadValue { get; set; }
        public Func<string?, string[]>? Source { get; set; }
        public readonly List<Func<string>> Lines = new List<Func<string>>();

        public Row(CheatKind kind, string name)
        {
            Info = new CheatInfo { Kind = kind, Name = (name ?? "").Trim() };
        }

        public Row(CheatKind kind, string id, string name, string group, string? tip)
        {
            Info = new CheatInfo { Id = id, Kind = kind, Name = name, Group = group, Tip = tip != null && tip.EndsWith("_desc") ? null : tip };
        }

        public void Patch(Harmony h) { }
        public string? Apply(double value, string? args, string? key = null) => Run?.Invoke(value, args, key);
        public void Off() => Stop?.Invoke();
        public double? Read() => ReadValue?.Invoke();

        public string[] Entries(string? parentKey)
        {
            if (Source != null) return Source(parentKey);
            if (Lines.Count == 0) return new string[0];
            return Lines.Select(l => { try { return l() ?? ""; } catch (Exception) { return ""; } })
                .Where(s => s.Trim().Length > 0).ToArray();
        }
    }
}
