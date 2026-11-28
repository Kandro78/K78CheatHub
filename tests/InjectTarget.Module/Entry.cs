namespace InjectTarget.Module
{
    public static class Entry
    {
        // Signature ExecuteInDefaultAppDomain needs: static int M(string).
        public static int Start(string arg)
        {
            System.IO.File.AppendAllText(arg, "ran\n");
            return 0;
        }

        // A module whose start fails (the game's 2).
        public static int Fail(string arg)
        {
            System.IO.File.AppendAllText(arg, "failed\n");
            return 2;
        }
    }
}
