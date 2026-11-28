using System.Collections.Generic;

namespace TrainerModule
{
    // Each Cheats\*.cs file fills its part of the list.
    public static partial class Cheats
    {
        public static IEnumerable<ICheat> All()
        {
            var list = new List<ICheat>();
            AddPlayerCheats(list);
            AddWorldCheats(list);
            AddBuffCheats(list); // long list, so last
            return list;
        }

        static partial void AddPlayerCheats(List<ICheat> list);
        static partial void AddWorldCheats(List<ICheat> list);
        static partial void AddBuffCheats(List<ICheat> list);
    }
}
