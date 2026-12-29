// Attribute namespaces of newer Unity versions: the life cycle attributes (Unity.Scripting.LifecycleManagement) and Burst
// (no-ops: the code runs as normal C#). Nothing here copies Unity code; the members follow Unity's public documentation.
using System;

namespace Unity.Scripting.LifecycleManagement
{
    // Unity 6.x attributes that steer when static state is reset and when code is initialised. The compatibility layer starts
    // the game once per process (no domain reload), so statics are never reset and these only have to exist.
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true)] public sealed class AutoStaticsCleanupAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true)] public sealed class NoAutoStaticsCleanupAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true)] public sealed class OnCodeLoadedAttribute : Attribute { public OnCodeLoadedAttribute() { } public OnCodeLoadedAttribute(int order) { } }
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true)] public sealed class OnCodeInitializingAttribute : Attribute { public OnCodeInitializingAttribute() { } public OnCodeInitializingAttribute(int order) { } }
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true)] public sealed class OnCodeUnloadingAttribute : Attribute { public OnCodeUnloadingAttribute() { } public OnCodeUnloadingAttribute(int order) { } }
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true)] public sealed class OnCodeUnloadedAttribute : Attribute { public OnCodeUnloadedAttribute() { } public OnCodeUnloadedAttribute(int order) { } }
    [AttributeUsage(AttributeTargets.All, AllowMultiple = true)] public sealed class OnCodeInitializedAttribute : Attribute { public OnCodeInitializedAttribute() { } public OnCodeInitializedAttribute(int order) { } }
}

namespace Unity.Burst
{
    public enum FloatPrecision { Standard = 0, High = 1, Medium = 2, Low = 3 }
    public enum FloatMode { Default = 0, Strict = 1, Deterministic = 2, Fast = 3 }
    public enum OptimizeFor { Default = 0, Performance = 1, Size = 2, FastCompilation = 3 }

    [AttributeUsage(AttributeTargets.Class | AttributeTargets.Struct | AttributeTargets.Method | AttributeTargets.Assembly, AllowMultiple = true)]
    public class BurstCompileAttribute : Attribute
    {
        public FloatPrecision FloatPrecision { get; set; }
        public FloatMode FloatMode { get; set; }
        public bool CompileSynchronously { get; set; }
        public bool Debug { get; set; }
        public bool DisableSafetyChecks { get; set; }
        public bool DisableDirectCall { get; set; }
        public bool SkipLocalsInit { get; set; }
        public OptimizeFor OptimizeFor { get; set; }
        public BurstCompileAttribute() { }
        public BurstCompileAttribute(FloatPrecision floatPrecision, FloatMode floatMode) { FloatPrecision = floatPrecision; FloatMode = floatMode; }
        public BurstCompileAttribute(FloatMode floatMode) { FloatMode = floatMode; }
        public BurstCompileAttribute(FloatPrecision floatPrecision) { FloatPrecision = floatPrecision; }
    }

    [AttributeUsage(AttributeTargets.Method, AllowMultiple = false)] public class BurstDiscardAttribute : Attribute { }
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Class | AttributeTargets.Struct | AttributeTargets.Assembly, AllowMultiple = true)] public class BurstCompilerOptionsAttribute : Attribute { }

    public static class BurstCompiler
    {
        public static bool IsEnabled => false;
        public static bool IsLoadAdditionalLibrarySupported() => false;
    }
}

namespace Unity.Burst.CompilerServices
{
    public static class Hint
    {
        public static bool Likely(bool condition) => condition;
        public static bool Unlikely(bool condition) => condition;
        public static void Assume(bool condition) { }
    }
}
