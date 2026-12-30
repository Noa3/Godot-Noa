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
        public static string processorType => "x86-64";
        public static int processorFrequency => 3000;
        public static string graphicsDeviceName => Godot.RenderingServer.GetVideoAdapterName();
        public static string graphicsDeviceVendor => Godot.RenderingServer.GetVideoAdapterVendor();
        public static string graphicsDeviceVersion => Godot.RenderingServer.GetVideoAdapterApiVersion();
        public static int graphicsMemorySize => 4096;
        public static int graphicsShaderLevel => 50;
        public static int maxTextureSize => 16384;
        public static bool supportsComputeShaders => true;
        public static bool supportsAsyncGPUReadback => true;
        public static bool supportsShadows => true;
        public static bool supportsAudio => true;
        public static bool supportsVibration => false;
        public static bool supportsAccelerometer => false;
        public static bool supportsGyroscope => false;
        public static bool supportsLocationService => false;
        public static bool supportsRawShadowDepthSampling => true;
        public static int supportedRenderTargetCount => 8;
        public static DeviceType deviceType => Godot.OS.HasFeature("mobile") ? DeviceType.Handheld : DeviceType.Desktop;
        public static BatteryStatus batteryStatus => BatteryStatus.Unknown;
        public static float batteryLevel => -1f;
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
        public static void Label(Rect position, string text) { UnityStub.NoOp("IMGUI (GUI.*)"); }
        public static bool Button(Rect position, string text) { UnityStub.NoOp("IMGUI (GUI.*)"); return false; }
        public static void Box(Rect position, string text) { }
        public static string TextField(Rect position, string text) => text;
        public static void Label(Rect position, GUIContent content) { }
        public static void Label(Rect position, string text, GUIStyle style) { }
        public static bool Button(Rect position, GUIContent content) => false;
        public static bool Button(Rect position, string text, GUIStyle style) => false;
        public static void Box(Rect position, GUIContent content) { }
        public static bool Toggle(Rect position, bool value, string text) => value;
        public static float HorizontalSlider(Rect position, float value, float leftValue, float rightValue) => value;
        public static void DrawTexture(Rect position, Texture image) { }
        public static void BeginGroup(Rect position) { }
        public static void EndGroup() { }
        public static Color contentColor = new Color(1, 1, 1, 1);
        public static Color backgroundColor = new Color(1, 1, 1, 1);
        public static int depth;
        public static GUISkin skin = new GUISkin();
    }

    public class GUISkin
    {
        public GUIStyle label = new GUIStyle(), box = new GUIStyle(), button = new GUIStyle(), textField = new GUIStyle(), toggle = new GUIStyle(), window = new GUIStyle();
        public GUIStyle GetStyle(string name) => new GUIStyle();
    }
    public class GUIStyleState { public Color textColor = Color.white; public Texture2D background; }
    public enum FontStyle { Normal, Bold, Italic, BoldAndItalic }
    public enum TextClipping { Overflow, Clip }
    public class GUIStyle
    {
        public GUIStyle() { }
        public GUIStyle(GUIStyle other) { fontSize = other.fontSize; fontStyle = other.fontStyle; alignment = other.alignment; }
        public int fontSize;
        public FontStyle fontStyle;
        public TextAnchor alignment;
        public bool wordWrap, richText, stretchWidth = true, stretchHeight;
        public TextClipping clipping;
        public float fixedWidth, fixedHeight;
        public GUIStyleState normal = new GUIStyleState(), hover = new GUIStyleState(), active = new GUIStyleState(), focused = new GUIStyleState();
        public static implicit operator GUIStyle(string name) => new GUIStyle();
        public float CalcHeight(GUIContent content, float width) => CalcSize(content).y;
        public Vector2 CalcSize(GUIContent content) => new Vector2((content?.text?.Length ?? 0) * Mathf.Max(1, fontSize == 0 ? 14 : fontSize) * 0.5f, fontSize == 0 ? 20f : fontSize + 6f);
    }
    public class GUIContent
    {
        public string text = "", tooltip = ""; public Texture image;
        public GUIContent() { }
        public GUIContent(string text) { this.text = text; }
        public GUIContent(string text, string tooltip) { this.text = text; this.tooltip = tooltip; }
        public GUIContent(Texture image) { this.image = image; }
        public static GUIContent none = new GUIContent();
        public static implicit operator GUIContent(string text) => new GUIContent(text);
    }
    public class GUILayoutOption { }

    public static class GUILayout
    {
        public static void Label(string text, params object[] options) { UnityStub.NoOp("IMGUI (GUILayout.*)"); }
        public static bool Button(string text, params object[] options) { UnityStub.NoOp("IMGUI (GUILayout.*)"); return false; }
        public static string TextField(string text, params object[] options) => text;
        public static void BeginArea(Rect screenRect) { }
        public static void EndArea() { }
        public static void BeginHorizontal(params object[] options) { }
        public static void EndHorizontal() { }
        public static void BeginVertical(params object[] options) { }
        public static void EndVertical() { }
        public static void Label(GUIContent content, params object[] options) { }
        public static bool Button(GUIContent content, params object[] options) => false;
        public static void Box(string text, params object[] options) { }
        public static void Box(GUIContent content, params object[] options) { }
        public static void Box(Texture image, params object[] options) { }
        public static void Box(GUIContent content, GUIStyle style, params object[] options) { }
        public static void Box(string text, GUIStyle style, params object[] options) { }
        public static bool Toggle(bool value, string text, params object[] options) => value;
        public static float HorizontalSlider(float value, float leftValue, float rightValue, params object[] options) => value;
        public static Vector2 BeginScrollView(Vector2 scrollPosition, params object[] options) => scrollPosition;
        public static void EndScrollView() { }
        public static GUILayoutOption Width(float width) => new GUILayoutOption();
        public static GUILayoutOption Height(float height) => new GUILayoutOption();
        public static GUILayoutOption MinWidth(float width) => new GUILayoutOption();
        public static GUILayoutOption MaxWidth(float width) => new GUILayoutOption();
        public static GUILayoutOption ExpandWidth(bool expand) => new GUILayoutOption();
        public static GUILayoutOption ExpandHeight(bool expand) => new GUILayoutOption();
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
