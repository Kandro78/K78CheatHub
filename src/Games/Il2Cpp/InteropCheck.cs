using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Reflection.Emit;
using Il2CppInterop.Runtime;
using Il2CppInterop.Runtime.InteropTypes;

namespace TrainerModule
{
    // CheckInterop, shared by the IL2CPP game modules (each adds PatchTargets): the shipped interop assemblies match one
    // game build. Il2CppInterop finds each game class by name and each method by its metadata token (GetIl2CppMethodByToken), so after a game update a class can be gone or a token can name
    // another method. Before anything is patched, every interop method this module's code calls (read from its IL, so the
    // mod's cheats are covered without a hand-kept list) and every method the mod's Patches.Apply patches by name is checked:
    // its class must exist under its native name, a field accessor's field must resolve, and a method's resolved
    // MethodInfo must carry the same name (a missing one comes back as a stand-in named "<class>::<token>").
    internal static partial class InteropCheck
    {
        // The methods the game's mod patches by name (Patches.Apply), per game module.
        internal static partial IEnumerable<MethodBase> PatchTargets();

        // Game interop methods: on a non-generic Il2Cpp object type outside the Il2Cpp* base library assemblies.
        internal static List<MethodBase> Members(out List<string> unresolved)
        {
            var found = new HashSet<MethodBase>(PatchTargets()) { Native.PerFrame() }; // hooked by name too
            unresolved = new List<string>();
            foreach (var type in typeof(InteropCheck).Assembly.GetTypes())
                foreach (var m in Methods(type))
                    foreach (var (op, member) in Refs(m, unresolved))
                        if (member is MethodBase target && IsGame(target)) found.Add(target);
            return found.OrderBy(m => m.DeclaringType!.FullName).ThenBy(m => m.Name).ToList();
        }

        static bool IsGame(MethodBase m)
        {
            var t = m.DeclaringType;
            return t != null && !t.IsGenericType && !m.IsGenericMethod && t.IsSubclassOf(typeof(Il2CppObjectBase))
                   && !t.Assembly.GetName().Name!.StartsWith("Il2Cpp", StringComparison.Ordinal);
        }

        static IEnumerable<MethodBase> Methods(Type t) =>
            t.GetMethods(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly).Cast<MethodBase>()
                .Concat(t.GetConstructors(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic));

        // In the game, from the first main-thread tick: null when everything resolves, else the first missing name.
        internal static string FirstMissing()
        {
            var members = Members(out var unresolved);
            if (unresolved.Count > 0) return unresolved[0];
            var classes = new Dictionary<Type, bool>();
            foreach (var m in members)
            {
                string name = m.DeclaringType!.FullName + "." + m.Name;
                if (!ClassExists(m.DeclaringType, classes)) return m.DeclaringType.FullName;
                var field = PointerField(m);
                if (field == null) continue; // icalls and the like: nothing resolved by token
                var p = (IntPtr)field.GetValue(null)!; // runs the class's static constructor, safe now its class exists
                if (p == IntPtr.Zero) return name;
                if (field.Name.StartsWith("NativeMethodInfoPtr_", StringComparison.Ordinal) && IL2CPP.il2cpp_method_get_name_(p) != m.Name)
                    return name + " (resolves to " + IL2CPP.il2cpp_method_get_name_(p) + ")";
            }
            return null;
        }

        // Checked without touching the type itself: its static constructor would pass a missing class (0) to il2cpp_runtime_class_init.
        static bool ClassExists(Type t, Dictionary<Type, bool> seen)
        {
            if (seen.TryGetValue(t, out bool ok)) return ok;
            var n = NativeName(t);
            ok = n != null && (n.Length == 3
                ? IL2CPP.GetIl2CppClass(n[0], n[1], n[2]) != IntPtr.Zero
                : t.DeclaringType != null && ClassExists(t.DeclaringType, seen) && IL2CPP.GetIl2CppNestedType(ClassPtr(t.DeclaringType), n[0]) != IntPtr.Zero);
            seen[t] = ok;
            return ok;
        }

        static IntPtr ClassPtr(Type t)
        {
            var n = NativeName(t)!;
            return n.Length == 3 ? IL2CPP.GetIl2CppClass(n[0], n[1], n[2]) : IL2CPP.GetIl2CppNestedType(ClassPtr(t.DeclaringType!), n[0]);
        }

        // The native name the type's static constructor looks up: { image, namespace, name } for GetIl2CppClass, { name }
        // for GetIl2CppNestedType (nested in the declaring type). Null if the type has no such lookup.
        internal static string[] NativeName(Type t)
        {
            var cctor = t.TypeInitializer;
            var body = cctor?.GetMethodBody()?.GetILAsByteArray();
            if (body == null) return null;
            var strings = new List<string>();
            foreach (var (op, token) in Decode(body))
            {
                if (op == OpCodes.Ldstr) strings.Add(t.Module.ResolveString(token));
                else if (op == OpCodes.Call)
                {
                    var called = t.Module.ResolveMethod(token);
                    if (called?.DeclaringType != typeof(IL2CPP)) continue;
                    if (called.Name == "GetIl2CppClass" && strings.Count >= 3) return strings.Skip(strings.Count - 3).ToArray();
                    if (called.Name == "GetIl2CppNestedType" && strings.Count >= 1) return new[] { strings[strings.Count - 1] };
                }
            }
            return null;
        }

        // The generated pointer the method reads first: NativeMethodInfoPtr_* (a method) or NativeFieldInfoPtr_* (a field accessor).
        internal static FieldInfo PointerField(MethodBase m)
        {
            var body = m.GetMethodBody()?.GetILAsByteArray();
            if (body == null) return null;
            foreach (var (op, token) in Decode(body))
            {
                if (op != OpCodes.Ldsfld) continue;
                var f = m.Module.ResolveField(token);
                if (f != null && f.FieldType == typeof(IntPtr) && f.DeclaringType == m.DeclaringType
                    && (f.Name.StartsWith("NativeMethodInfoPtr_", StringComparison.Ordinal) || f.Name.StartsWith("NativeFieldInfoPtr_", StringComparison.Ordinal)))
                    return f;
            }
            return null;
        }

        // Members a method's IL names (calls, field loads and stores, ldtoken, ldftn). A reference that does not resolve
        // (an interop assembly or member gone) is added to unresolved.
        internal static IEnumerable<(OpCode op, MemberInfo member)> Refs(MethodBase m, List<string> unresolved = null)
        {
            var body = m.GetMethodBody()?.GetILAsByteArray();
            if (body == null) yield break;
            var typeArgs = m.DeclaringType!.IsGenericType ? m.DeclaringType.GetGenericArguments() : null;
            var methodArgs = m.IsGenericMethod ? m.GetGenericArguments() : null;
            foreach (var (op, token) in Decode(body))
            {
                var kind = op.OperandType;
                if (kind != OperandType.InlineMethod && kind != OperandType.InlineField && kind != OperandType.InlineTok) continue;
                MemberInfo member = null;
                try { member = m.Module.ResolveMember(token, typeArgs, methodArgs); }
                catch (Exception e) { unresolved?.Add(m.DeclaringType.FullName + "." + m.Name + ": " + e.Message); }
                if (member != null) yield return (op, member);
            }
        }

        static readonly Dictionary<short, OpCode> codes = typeof(OpCodes).GetFields(BindingFlags.Public | BindingFlags.Static)
            .Select(f => (OpCode)f.GetValue(null)!).ToDictionary(o => o.Value);

        // ECMA-335 III: one or two opcode bytes (0xFE prefix), then an operand whose size the opcode's OperandType gives.
        internal static IEnumerable<(OpCode op, int token)> Decode(byte[] il)
        {
            for (int i = 0; i < il.Length;)
            {
                short value = il[i++];
                if (value == 0xFE) value = unchecked((short)(0xFE00 | il[i++]));
                var op = codes[value];
                int size = op.OperandType switch
                {
                    OperandType.InlineNone => 0,
                    OperandType.ShortInlineBrTarget or OperandType.ShortInlineI or OperandType.ShortInlineVar => 1,
                    OperandType.InlineVar => 2,
                    OperandType.InlineI8 or OperandType.InlineR => 8,
                    OperandType.InlineSwitch => 4 + 4 * BitConverter.ToInt32(il, i),
                    _ => 4,
                };
                yield return (op, size == 4 ? BitConverter.ToInt32(il, i) : 0);
                i += size;
            }
        }
    }
}
