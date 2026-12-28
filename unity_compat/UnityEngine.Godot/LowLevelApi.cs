// Unity's low-level and system types that foreign projects reference.
// PlayerLoop is recorded but not executed: the engine's own main loop runs.
using System;
using System.Runtime.InteropServices;

namespace UnityEngine.LowLevel
{
    public struct PlayerLoopSystem
    {
        public delegate void UpdateFunction();
        public Type type;
        public PlayerLoopSystem[] subSystemList;
        public UpdateFunction updateDelegate;
        public IntPtr updateFunction;
        public IntPtr loopConditionFunction;
    }

    public static class PlayerLoop
    {
        static PlayerLoopSystem current = new PlayerLoopSystem { subSystemList = new PlayerLoopSystem[0] };
        public static PlayerLoopSystem GetCurrentPlayerLoop() => current;
        public static PlayerLoopSystem GetDefaultPlayerLoop()
        {
            Type[] t = { typeof(UnityEngine.PlayerLoop.TimeUpdate), typeof(UnityEngine.PlayerLoop.Initialization), typeof(UnityEngine.PlayerLoop.EarlyUpdate),
                typeof(UnityEngine.PlayerLoop.FixedUpdate), typeof(UnityEngine.PlayerLoop.PreUpdate), typeof(UnityEngine.PlayerLoop.Update),
                typeof(UnityEngine.PlayerLoop.PreLateUpdate), typeof(UnityEngine.PlayerLoop.PostLateUpdate) };
            var list = new PlayerLoopSystem[t.Length];
            for (int i = 0; i < t.Length; i++) list[i] = new PlayerLoopSystem { type = t[i], subSystemList = new PlayerLoopSystem[0] };
            return new PlayerLoopSystem { subSystemList = list };
        }
        public static void SetPlayerLoop(PlayerLoopSystem loop) { current = loop; }
    }
}

namespace UnityEngine.PlayerLoop
{
    public struct TimeUpdate { }
    public struct Initialization { }
    public struct EarlyUpdate { }
    public struct FixedUpdate { }
    public struct PreUpdate { }
    public struct Update { }
    public struct PreLateUpdate { }
    public struct PostLateUpdate { }
}

namespace UnityEngine.Rendering
{
    public enum GraphicsDeviceType { Direct3D11 = 2, Null = 4, OpenGLES2 = 8, OpenGLES3 = 11, PlayStation4 = 13, XboxOne = 15, Metal = 16, OpenGLCore = 17, Direct3D12 = 18, Vulkan = 21 }
}

namespace UnityEngine
{
    public static class SystemInfo
    {
        public static Rendering.GraphicsDeviceType graphicsDeviceType => Rendering.GraphicsDeviceType.Vulkan;
        public static string deviceUniqueIdentifier => "godotn-device";
        public static string deviceName => Environment.MachineName;
        public static string deviceModel => Environment.MachineName;
        public static string operatingSystem => Environment.OSVersion.ToString();
        public static int processorCount => Environment.ProcessorCount;
        public static int systemMemorySize => 8192;
        public static bool supportsInstancing => true;
    }
}

namespace Unity.Collections.LowLevel.Unsafe
{
    public static unsafe class UnsafeUtility
    {
        public static bool IsBlittable(Type t) => t.IsPrimitive || (t.IsValueType && !t.IsGenericType);
        public static void MemCpy(void* destination, void* source, long size) => Buffer.MemoryCopy(source, destination, size, size);
        public static int SizeOf<T>() where T : unmanaged => sizeof(T);
    }
}

namespace UnityEngine
{
    // Immediate-mode GUI: compile stubs, nothing is drawn.
    public static class GUI
    {
        public static bool enabled = true;
        public static Color color = new Color(1, 1, 1, 1);
        public static void Label(Rect position, string text) { }
        public static bool Button(Rect position, string text) => false;
        public static void Box(Rect position, string text) { }
        public static string TextField(Rect position, string text) => text;
    }

    public static class GUILayout
    {
        public static void Label(string text, params object[] options) { }
        public static bool Button(string text, params object[] options) => false;
        public static string TextField(string text, params object[] options) => text;
        public static void BeginArea(Rect screenRect) { }
        public static void EndArea() { }
        public static void BeginHorizontal(params object[] options) { }
        public static void EndHorizontal() { }
        public static void BeginVertical(params object[] options) { }
        public static void EndVertical() { }
        public static void Space(float pixels) { }
        public static void FlexibleSpace() { }
    }
}

namespace UnityEngine
{
    public partial class GameObject
    {
        public SceneManagement.Scene scene => SceneManagement.SceneManager.GetActiveScene();
    }
}
