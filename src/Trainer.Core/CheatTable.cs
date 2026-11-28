using System;
using System.Collections.Generic;
using System.Linq;

namespace Trainer.Core
{
    // Not thread-safe: the module touches it only on the game thread.
    public class CheatTable
    {
        readonly List<CheatInfo> list = new List<CheatInfo>();
        readonly Dictionary<string, CheatInfo> byId = new Dictionary<string, CheatInfo>();

        public IReadOnlyList<CheatInfo> All => list;
        public IEnumerable<CheatInfo> ActiveToggles => list.Where(c => c.Kind == CheatKind.Toggle && c.Value != 0 && !c.Broken);

        public void Add(CheatInfo c) { list.Add(c); byId.Add(c.Id, c); }
        public CheatInfo Get(string id) => byId[id];
        public bool TryGet(string id, out CheatInfo c) => byId.TryGetValue(id, out c!);

        public bool Set(string id, double value)
        {
            if (double.IsNaN(value) || double.IsInfinity(value)) return false; // NaN would reach the save
            if (!byId.TryGetValue(id, out var c) || c.Broken) return false;
            // Toggles are on/off whatever Min/Max say: most modules' rows leave Max at 0, which clamped every "on" to off.
            c.Value = c.Kind == CheatKind.Toggle ? (value != 0 ? 1 : 0) : Math.Max(c.Min, Math.Min(c.Max, value));
            return true;
        }

        public void MarkBroken(string id, string error)
        {
            var c = byId[id];
            c.Broken = true;
            c.Error = error;
            if (c.Kind == CheatKind.Toggle) c.Value = 0;
        }

        public void AllOff()
        {
            foreach (var c in list) if (c.Kind == CheatKind.Toggle) c.Value = 0;
        }
    }
}
