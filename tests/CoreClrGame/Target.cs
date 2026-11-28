using System.Runtime.CompilerServices;

public static class Target
{
    [MethodImpl(MethodImplOptions.NoInlining)]
    public static int Value() => 1;
}
