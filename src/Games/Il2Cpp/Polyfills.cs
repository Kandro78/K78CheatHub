// Shared by the IL2CPP game modules. Unity 6 interop assemblies (UnityEngine.CoreModule, VampireSurvivors.Runtime) declare
// public copies of the nullable attributes, which clash with the BCL's (CS0656). A type in source wins over referenced
// ones (CS0436, silenced).
#pragma warning disable CS0436, CS0649
namespace System.Runtime.CompilerServices
{
    [AttributeUsage(AttributeTargets.All, Inherited = false)]
    internal sealed class NullableAttribute : Attribute
    {
        public readonly byte[] NullableFlags;
        public NullableAttribute(byte flag) { NullableFlags = new[] { flag }; }
        public NullableAttribute(byte[] flags) { NullableFlags = flags; }
    }

    [AttributeUsage(AttributeTargets.All, Inherited = false)]
    internal sealed class NullableContextAttribute : Attribute
    {
        public readonly byte Flag;
        public NullableContextAttribute(byte flag) { Flag = flag; }
    }
}
