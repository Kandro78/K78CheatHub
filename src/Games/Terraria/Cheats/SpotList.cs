using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace TrainerModule
{
    // Named teleport spots per world (by world ID), kept as "world<TAB>name<TAB>x<TAB>y" lines.
    public class SpotList
    {
        readonly List<(int world, string name, float x, float y)> spots = new List<(int, string, float, float)>();

        static string Clean(string name) => name.Replace('\t', ' ').Replace('\r', ' ').Replace('\n', ' ').Trim();

        public void Save(int world, string name, float x, float y)
        {
            name = Clean(name);
            spots.RemoveAll(s => s.world == world && string.Equals(s.name, name, StringComparison.OrdinalIgnoreCase));
            spots.Add((world, name, x, y));
        }

        public (float x, float y)? Find(int world, string name)
        {
            name = Clean(name);
            foreach (var s in spots)
                if (s.world == world && string.Equals(s.name, name, StringComparison.OrdinalIgnoreCase)) return (s.x, s.y);
            return null;
        }

        public string[] Names(int world) => spots.Where(s => s.world == world).Select(s => s.name).ToArray();

        public string Format() => string.Join("\n", spots.Select(s =>
            string.Join("\t", s.world.ToString(CultureInfo.InvariantCulture), s.name, s.x.ToString("R", CultureInfo.InvariantCulture), s.y.ToString("R", CultureInfo.InvariantCulture))));

        public static SpotList Parse(string text)
        {
            var list = new SpotList();
            foreach (var line in text.Split('\n'))
            {
                var p = line.TrimEnd('\r').Split('\t');
                if (p.Length == 4 && int.TryParse(p[0], NumberStyles.Integer, CultureInfo.InvariantCulture, out var w)
                    && float.TryParse(p[2], NumberStyles.Float, CultureInfo.InvariantCulture, out var x)
                    && float.TryParse(p[3], NumberStyles.Float, CultureInfo.InvariantCulture, out var y))
                    list.spots.Add((w, p[1], x, y));
            }
            return list;
        }
    }
}
