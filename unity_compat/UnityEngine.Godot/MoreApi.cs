using System;
using System.Collections.Generic;
using System.Linq;

// Parts of the UnityEngine API that scripts of foreign projects use all over the place: finding and enumerating objects,
// SendMessage, Application/Screen/Cursor/PlayerPrefs/Resources, renderers, lights and the character controller.
// Behavior follows Unity's documentation; wrappers sit on the Godot nodes the importer made.
namespace UnityEngine
{
    public enum FindObjectsSortMode { None, InstanceID }
    public enum FindObjectsInactive { Exclude, Include }

    public partial class Object
    {
        internal static IEnumerable<GameObject> AllGameObjects(bool includeInactive)
        {
            var stack = new Stack<Godot.Node>();
            var roots = new List<Godot.Node>(UnityRuntime.SearchRoots());
            for (int r = roots.Count - 1; r >= 0; r--) stack.Push(roots[r]);
            while (stack.Count > 0)
            {
                var n = stack.Pop();
                if (GameObject.IsGameObjectNode(n))
                {
                    var go = GameObject.FromNode(n);
                    if (go != null && (includeInactive || go.activeInHierarchy)) yield return go;
                }
                var kids = n.GetChildren();
                for (int i = kids.Count - 1; i >= 0; i--) stack.Push(kids[i]);
            }
        }

        public static T[] FindObjectsOfType<T>(bool includeInactive = false) where T : Object
        {
            var result = new List<T>();
            foreach (var go in AllGameObjects(includeInactive))
            {
                if (typeof(T) == typeof(GameObject) || typeof(T) == typeof(Object)) { result.Add((T)(object)go); continue; }
                foreach (var c in go.GetComponents<T>()) result.Add(c);
            }
            if (UnityTrace.Any) UnityTrace.Find(typeof(T), "FindObjectsOfType", result.Cast<Object>(), includeInactive);
            return result.ToArray();
        }
        public static Object[] FindObjectsOfType(Type type, bool includeInactive = false)
        {
            var result = new List<Object>();
            foreach (var go in AllGameObjects(includeInactive))
            {
                if (type == typeof(GameObject)) { result.Add(go); continue; }
                var c = go.GetComponentOfType(type) as Object;
                if (c != null) result.Add(c);
            }
            if (UnityTrace.Any) UnityTrace.Find(type, "FindObjectsOfType", result, includeInactive);
            return result.ToArray();
        }
        public static T FindObjectOfType<T>(bool includeInactive = false) where T : Object => FindObjectsOfType<T>(includeInactive).FirstOrDefault();
        public static Object FindObjectOfType(Type type) => FindObjectsOfType(type).FirstOrDefault();
        public static T FindFirstObjectByType<T>() where T : Object => FindObjectOfType<T>();
        public static T FindAnyObjectByType<T>() where T : Object => FindObjectOfType<T>();
        public static T FindFirstObjectByType<T>(FindObjectsInactive inactive) where T : Object => FindObjectOfType<T>(inactive == FindObjectsInactive.Include);
        public static T FindAnyObjectByType<T>(FindObjectsInactive inactive) where T : Object => FindObjectOfType<T>(inactive == FindObjectsInactive.Include);
        public static T[] FindObjectsByType<T>(FindObjectsSortMode sortMode) where T : Object => FindObjectsOfType<T>();
        public static T[] FindObjectsByType<T>(FindObjectsInactive inactive, FindObjectsSortMode sortMode) where T : Object => FindObjectsOfType<T>(inactive == FindObjectsInactive.Include);
        public static void DestroyImmediate(Object obj) => Destroy(obj);
        public int GetInstanceID() => System.Runtime.CompilerServices.RuntimeHelpers.GetHashCode(this);
        public HideFlags hideFlags { get; set; }
    }

    [Flags] public enum HideFlags { None = 0, HideInHierarchy = 1, HideInInspector = 2, DontSaveInEditor = 4, NotEditable = 8, DontSaveInBuild = 16, DontUnloadUnusedAsset = 32, DontSave = 52, HideAndDontSave = 61 }

    public partial class GameObject
    {
        public T[] GetComponents<T>() where T : class
        {
            var list = new List<T>();
            foreach (var c in AllComponents()) if (c is T t) list.Add(t);
            if (list.Count == 0) { var b = GetComponent<T>(); if (b != null) list.Add(b); }
            return list.ToArray();
        }
        public void GetComponents<T>(List<T> results) where T : class { results.Clear(); results.AddRange(GetComponents<T>()); }
        public Component[] GetComponents(Type type) { var o = GetComponentOfType(type) as Component; return o == null ? new Component[0] : new[] { o }; }

        public T[] GetComponentsInChildren<T>(bool includeInactive = false) where T : class
        {
            var list = new List<T>();
            void Walk(GameObject go)
            {
                if (!includeInactive && !go.activeSelf) return;
                list.AddRange(go.GetComponents<T>());
                foreach (var child in go.transform.Children()) Walk(child.gameObject);
            }
            Walk(this);
            return list.ToArray();
        }
        public void GetComponentsInChildren<T>(List<T> results) where T : class { results.Clear(); results.AddRange(GetComponentsInChildren<T>()); }
        public void GetComponentsInChildren<T>(bool includeInactive, List<T> results) where T : class { results.Clear(); results.AddRange(GetComponentsInChildren<T>(includeInactive)); }
        public T[] GetComponentsInParent<T>(bool includeInactive = false) where T : class
        {
            var list = new List<T>();
            for (var go = this; go != null; go = go.transform.parent?.gameObject)
                if (includeInactive || go.activeSelf) list.AddRange(go.GetComponents<T>());
            return list.ToArray();
        }
        // Non-generic overloads (the type is only known at run time, interfaces included).
        public Component GetComponentInChildren(Type type, bool includeInactive = false)
        {
            if (!includeInactive && !activeInHierarchy) return null;
            return GetComponentOfType(type) as Component ?? transform.Children().Select(c => c.gameObject.GetComponentInChildren(type, includeInactive)).FirstOrDefault(c => c != null);
        }
        public Component[] GetComponentsInChildren(Type type, bool includeInactive = false)
        {
            var list = new List<Component>();
            void Walk(GameObject g)
            {
                if (!includeInactive && !g.activeSelf) return;
                foreach (var c in g.AllComponents()) if (type.IsInstanceOfType(c)) list.Add(c);
                foreach (var child in g.transform.Children()) Walk(child.gameObject);
            }
            Walk(this);
            return list.ToArray();
        }
        public Component GetComponentInParent(Type type, bool includeInactive = false)
        {
            for (var g = this; g != null; g = g.transform.parent?.gameObject)
            {
                if (!includeInactive && !g.activeSelf) continue;
                var c = g.GetComponentOfType(type) as Component;
                if (c != null) return c;
            }
            return null;
        }
        public Component[] GetComponentsInParent(Type type, bool includeInactive = false)
        {
            var list = new List<Component>();
            for (var g = this; g != null; g = g.transform.parent?.gameObject)
            {
                if (!includeInactive && !g.activeSelf) continue;
                foreach (var c in g.AllComponents()) if (type.IsInstanceOfType(c)) list.Add(c);
            }
            return list.ToArray();
        }
        public Component GetComponent(Type type) => GetComponentOfType(type) as Component;
        public T GetComponentInChildren<T>(bool includeInactive) where T : class
        {
            var own = GetComponent<T>();
            if (own != null) return own;
            foreach (var child in transform.Children()) { if (!includeInactive && !child.gameObject.activeSelf) continue; var r = child.gameObject.GetComponentInChildren<T>(includeInactive); if (r != null) return r; }
            return null;
        }

        public static GameObject[] FindGameObjectsWithTag(string tag)
        {
            var result = new List<GameObject>();
            foreach (var go in Object.AllGameObjects(false)) if (go.CompareTag(tag)) result.Add(go);
            return result.ToArray();
        }

        public void SendMessage(string methodName) => SendMessage(methodName, null, SendMessageOptions.RequireReceiver);
        public void SendMessage(string methodName, object value) => SendMessage(methodName, value, SendMessageOptions.RequireReceiver);
        public void SendMessage(string methodName, SendMessageOptions options) => SendMessage(methodName, null, options);
        public void SendMessage(string methodName, object value, SendMessageOptions options)
        {
            bool any = false;
            foreach (var c in AllComponents()) if (c is MonoBehaviour mb) { mb.SendMessageInternal(methodName, value); any = true; }
            if (!any && options == SendMessageOptions.RequireReceiver) Debug.LogError($"SendMessage {methodName} has no receiver!");
        }
        public void SendMessageUpwards(string methodName) => SendMessageUpwards(methodName, null, SendMessageOptions.RequireReceiver);
        public void SendMessageUpwards(string methodName, object value) => SendMessageUpwards(methodName, value, SendMessageOptions.RequireReceiver);
        public void SendMessageUpwards(string methodName, SendMessageOptions options) => SendMessageUpwards(methodName, null, options);
        public void SendMessageUpwards(string methodName, object value, SendMessageOptions options)
        {
            for (var go = this; go != null; go = go.transform.parent?.gameObject) go.SendMessage(methodName, value, SendMessageOptions.DontRequireReceiver);
        }
        public void BroadcastMessage(string methodName) => BroadcastMessage(methodName, null, SendMessageOptions.RequireReceiver);
        public void BroadcastMessage(string methodName, object value) => BroadcastMessage(methodName, value, SendMessageOptions.RequireReceiver);
        public void BroadcastMessage(string methodName, SendMessageOptions options) => BroadcastMessage(methodName, null, options);
        public void BroadcastMessage(string methodName, object value, SendMessageOptions options)
        {
            SendMessage(methodName, value, SendMessageOptions.DontRequireReceiver);
            foreach (var child in transform.Children()) child.gameObject.BroadcastMessage(methodName, value, SendMessageOptions.DontRequireReceiver);
        }
    }

    public partial class Component
    {
        internal bool removed;
    }

    public partial class Component
    {
        public T[] GetComponents<T>() where T : class => gameObject.GetComponents<T>();
        public void GetComponents<T>(List<T> results) where T : class => gameObject.GetComponents(results);
        public T[] GetComponentsInChildren<T>(bool includeInactive = false) where T : class => gameObject.GetComponentsInChildren<T>(includeInactive);
        public T[] GetComponentsInParent<T>(bool includeInactive = false) where T : class => gameObject.GetComponentsInParent<T>(includeInactive);
        public Component GetComponent(Type type) => gameObject.GetComponent(type);
        public Component GetComponentInChildren(Type type, bool includeInactive = false) => gameObject.GetComponentInChildren(type, includeInactive);
        public Component[] GetComponentsInChildren(Type type, bool includeInactive = false) => gameObject.GetComponentsInChildren(type, includeInactive);
        public Component GetComponentInParent(Type type, bool includeInactive = false) => gameObject.GetComponentInParent(type, includeInactive);
        public Component[] GetComponentsInParent(Type type, bool includeInactive = false) => gameObject.GetComponentsInParent(type, includeInactive);
        public T GetComponentInChildren<T>(bool includeInactive) where T : class => gameObject.GetComponentInChildren<T>(includeInactive);
        public void SendMessage(string methodName) => gameObject.SendMessage(methodName);
        public void SendMessage(string methodName, object value) => gameObject.SendMessage(methodName, value);
        public void SendMessage(string methodName, object value, SendMessageOptions options) => gameObject.SendMessage(methodName, value, options);
        public void SendMessageUpwards(string methodName) => gameObject.SendMessageUpwards(methodName);
        public void SendMessageUpwards(string methodName, object value) => gameObject.SendMessageUpwards(methodName, value);
        public void BroadcastMessage(string methodName) => gameObject.BroadcastMessage(methodName);
        public void BroadcastMessage(string methodName, object value) => gameObject.BroadcastMessage(methodName, value);
    }

    public class PropertyAttribute : Attribute { public int order { get; set; } }

    // ---- Application, Screen, Cursor, PlayerPrefs ----

    public enum RuntimePlatform { OSXEditor, OSXPlayer, WindowsPlayer, WindowsEditor = 7, IPhonePlayer, Android = 11, LinuxPlayer = 13, LinuxEditor = 16, WebGLPlayer = 17 }
    public enum SystemLanguage { English = 10, German = 14, French = 13, Spanish = 34, Japanese = 22, Unknown = 40 }

    public static class Application
    {
        public static bool isPlaying => true;
        public static bool isEditor => false;
        static bool focused = true;
        public static bool isFocused => focused;
        public static event Action<bool> focusChanged;
        internal static void RaiseFocus(bool hasFocus)
        {
            if (focused == hasFocus) return;
            focused = hasFocus;
            focusChanged?.Invoke(hasFocus);
            UnityRuntime.NotifyFocus(hasFocus);
        }
        public static bool runInBackground { get; set; }
        public static int targetFrameRate { get => Godot.Engine.MaxFps; set => Godot.Engine.MaxFps = value < 0 ? 0 : value; }
        public static string productName => Godot.ProjectSettings.GetSetting("application/config/name").AsString();
        public static string companyName => "";
        public static string version => "1.0";
        public static string unityVersion => "6000.0";
        public static string identifier => productName;
        public static string dataPath => Godot.ProjectSettings.GlobalizePath("res://");
        public static string streamingAssetsPath => System.IO.Path.Combine(dataPath, "StreamingAssets");
        public static string persistentDataPath => Godot.OS.GetUserDataDir();
        public static string temporaryCachePath => System.IO.Path.GetTempPath();
        public static SystemLanguage systemLanguage => Godot.OS.GetLocale().StartsWith("de") ? SystemLanguage.German : SystemLanguage.English;
        public static bool isMobilePlatform => platform == RuntimePlatform.Android || platform == RuntimePlatform.IPhonePlayer;
        public static RuntimePlatform platform
        {
            get
            {
                switch (Godot.OS.GetName())
                {
                    case "Windows": return RuntimePlatform.WindowsPlayer;
                    case "macOS": return RuntimePlatform.OSXPlayer;
                    case "Android": return RuntimePlatform.Android;
                    case "iOS": return RuntimePlatform.IPhonePlayer;
                    case "Web": return RuntimePlatform.WebGLPlayer;
                    default: return RuntimePlatform.LinuxPlayer;
                }
            }
        }
        public static event Func<bool> wantsToQuit;
        public static bool CanStreamedLevelBeLoaded(string name) => UnityEngine.SceneManagement.SceneManager.InBuild(name);
        public static bool CanStreamedLevelBeLoaded(int index) => UnityEngine.SceneManagement.SceneManager.InBuild(index);
        public static void Quit() { PlayerPrefs.FlushIfDirty(); if (wantsToQuit != null) foreach (Func<bool> f in wantsToQuit.GetInvocationList()) if (!f()) return; UnityRuntime.RunQuit(); UnityRuntime.Tree?.Quit(); }
        public static void Quit(int exitCode) { PlayerPrefs.FlushIfDirty(); UnityRuntime.RunQuit(); UnityRuntime.Tree?.Quit(exitCode); }
        public static void OpenURL(string url) => Godot.OS.ShellOpen(url);
        public static int GetBuildTags() => 0;

        public delegate void LogCallback(string condition, string stackTrace, LogType type);
        public static event LogCallback logMessageReceived;
        public static event LogCallback logMessageReceivedThreaded;
        internal static void RaiseLog(string condition, LogType type) { logMessageReceived?.Invoke(condition, "", type); logMessageReceivedThreaded?.Invoke(condition, "", type); }
        public static event Action quitting;
        internal static void RaiseQuitting() => quitting?.Invoke();
    }

    public struct Resolution { public int width, height, refreshRate; }

    public static class Screen
    {
        static Godot.Vector2I Size => Godot.DisplayServer.WindowGetSize();
        public static int width => Size.X;
        public static int height => Size.Y;
        public static float dpi => Godot.DisplayServer.ScreenGetDpi();
        public static bool fullScreen
        {
            get { var m = Godot.DisplayServer.WindowGetMode(); return m == Godot.DisplayServer.WindowMode.Fullscreen || m == Godot.DisplayServer.WindowMode.ExclusiveFullscreen; }
            set => Godot.DisplayServer.WindowSetMode(value ? Godot.DisplayServer.WindowMode.Fullscreen : Godot.DisplayServer.WindowMode.Windowed);
        }
        public static Resolution currentResolution => new Resolution { width = width, height = height, refreshRate = (int)Godot.DisplayServer.ScreenGetRefreshRate() };
        public static Resolution[] resolutions => new[] { currentResolution };
        public static int sleepTimeout { get; set; }
        public static Rect safeArea => new Rect(0, 0, width, height);
        public static Rect[] cutouts => new Rect[0];
        public static void SetResolution(int w, int h, bool fullscreen) { fullScreen = fullscreen; if (!fullscreen) Godot.DisplayServer.WindowSetSize(new Godot.Vector2I(w, h)); }
        public static void SetResolution(int w, int h, bool fullscreen, int refreshRate) => SetResolution(w, h, fullscreen);
    }

    public enum CursorLockMode { None, Locked, Confined }
    public enum CursorMode { Auto, ForceSoftware }

    public static class Cursor
    {
        static CursorLockMode lockMode;
        public static bool visible
        {
            get => Godot.Input.MouseMode != Godot.Input.MouseModeEnum.Hidden && Godot.Input.MouseMode != Godot.Input.MouseModeEnum.Captured;
            set { if (lockMode == CursorLockMode.None) Godot.Input.MouseMode = value ? Godot.Input.MouseModeEnum.Visible : Godot.Input.MouseModeEnum.Hidden; }
        }
        public static CursorLockMode lockState
        {
            get => lockMode;
            set
            {
                lockMode = value;
                Godot.Input.MouseMode = value == CursorLockMode.Locked ? Godot.Input.MouseModeEnum.Captured : value == CursorLockMode.Confined ? Godot.Input.MouseModeEnum.Confined : Godot.Input.MouseModeEnum.Visible;
            }
        }
        public static void SetCursor(Texture2D texture, Vector2 hotspot, CursorMode cursorMode) { }
    }

    public static class PlayerPrefs
    {
        const string File = "user://unity_playerprefs.cfg";
        static Godot.ConfigFile cfg;
        static Godot.ConfigFile Cfg
        {
            get
            {
                if (cfg == null) { cfg = new Godot.ConfigFile(); cfg.Load(File); }
                return cfg;
            }
        }
        // Unity writes the preferences on its own (at the latest when the application quits); a script that never calls Save must
        // not lose them. A change is written once at the end of the frame.
        static bool dirty, pending;
        static void Touch()
        {
            dirty = true;
            if (pending) return;
            pending = true;
            Godot.Callable.From(() => { pending = false; FlushIfDirty(); }).CallDeferred();
        }
        internal static void FlushIfDirty() { if (dirty) { dirty = false; Cfg.Save(File); } }
        public static void SetInt(string key, int value) { Cfg.SetValue("prefs", key, value); Touch(); }
        public static void SetFloat(string key, float value) { Cfg.SetValue("prefs", key, value); Touch(); }
        public static void SetString(string key, string value) { Cfg.SetValue("prefs", key, value); Touch(); }
        public static int GetInt(string key, int defaultValue = 0) => Cfg.HasSectionKey("prefs", key) ? (int)Cfg.GetValue("prefs", key).AsInt64() : defaultValue;
        public static float GetFloat(string key, float defaultValue = 0f) => Cfg.HasSectionKey("prefs", key) ? (float)Cfg.GetValue("prefs", key).AsDouble() : defaultValue;
        public static string GetString(string key, string defaultValue = "") => Cfg.HasSectionKey("prefs", key) ? Cfg.GetValue("prefs", key).AsString() : defaultValue;
        public static bool HasKey(string key) => Cfg.HasSectionKey("prefs", key);
        public static void DeleteKey(string key) { if (Cfg.HasSectionKey("prefs", key)) { Cfg.EraseSectionKey("prefs", key); Touch(); } }
        public static void DeleteAll() { Cfg.Clear(); Touch(); }
        public static void Save() { dirty = false; Cfg.Save(File); }
    }

    // ---- Resources, TextAsset, AsyncOperation ----

    public class AsyncOperation : YieldInstruction
    {
        public bool isDone { get; internal set; }
        public float progress => isDone ? 1f : 0.9f;
        public bool allowSceneActivation { get; set; } = true;
        public int priority { get; set; }
        public event Action<AsyncOperation> completed;
        internal void Complete() { isDone = true; completed?.Invoke(this); }
    }
    public class ResourceRequest : AsyncOperation { public Object asset { get; internal set; } }

    public class TextAsset : Object
    {
        public string text { get; internal set; } = "";
        public byte[] bytes => System.Text.Encoding.UTF8.GetBytes(text);
        public TextAsset() { }
        public TextAsset(string text) { this.text = text; }
        public override string ToString() => text;
    }

    public static class Resources
    {
        static List<string> files;
        static List<string> Files
        {
            get
            {
                if (files != null) return files;
                files = new List<string>();
                void Walk(string dir, bool inResources)
                {
                    foreach (var d in Godot.DirAccess.GetDirectoriesAt(dir))
                    {
                        if (d.StartsWith(".")) continue;
                        Walk(dir.TrimEnd('/') + "/" + d, inResources || d == "Resources");
                    }
                    if (!inResources) return;
                    foreach (var f in Godot.DirAccess.GetFilesAt(dir))
                    {
                        var name = f.EndsWith(".import") ? f.Substring(0, f.Length - 7) : f;
                        if (name.EndsWith(".meta") || name.EndsWith(".remap")) continue;
                        var full = dir.TrimEnd('/') + "/" + name;
                        if (!files.Contains(full)) files.Add(full);
                    }
                }
                Walk("res://", false);
                return files;
            }
        }

        // The part of a path below its "Resources" folder, without the extension: Resources.Load("Sprites/Hero").
        static string KeyOf(string full)
        {
            int i = full.LastIndexOf("/Resources/", StringComparison.Ordinal);
            var rel = full.Substring(i + 11);
            int dot = rel.LastIndexOf('.');
            return dot > rel.LastIndexOf('/') ? rel.Substring(0, dot) : rel;
        }

        static Object LoadFile(string full, Type t)
        {
            var ext = System.IO.Path.GetExtension(full).ToLowerInvariant();
            if (ext == ".prefab") return GameObject.Prefab(full);
            if (ext == ".txt" || ext == ".json" || ext == ".xml" || ext == ".csv" || ext == ".bytes" || ext == ".html")
            {
                using var f = Godot.FileAccess.Open(full, Godot.FileAccess.ModeFlags.Read);
                return new TextAsset(f?.GetAsText() ?? "") { name = System.IO.Path.GetFileNameWithoutExtension(full) };
            }
            return UnityAssets.Load(full, t == typeof(Object) ? typeof(Object) : t) as Object;
        }

        public static T Load<T>(string path) where T : Object => (T)Load(path, typeof(T));
        public static Object Load(string path)  => Load(path, typeof(Object));
        public static Object Load(string path, Type type)
        {
            path = path.Replace('\\', '/');
            foreach (var f in Files)
                if (KeyOf(f) == path)
                {
                    var o = LoadFile(f, type);
                    if (o != null && (type.IsInstanceOfType(o) || type == typeof(Object))) return o;
                }
            return null;
        }
        public static T[] LoadAll<T>(string path) where T : Object
        {
            path = path.Replace('\\', '/').TrimEnd('/');
            var result = new List<T>();
            foreach (var f in Files)
            {
                var key = KeyOf(f);
                if (path.Length > 0 && !key.StartsWith(path + "/") && key != path) continue;
                if (LoadFile(f, typeof(T)) is T o) result.Add(o);
            }
            return result.ToArray();
        }
        public static ResourceRequest LoadAsync<T>(string path) where T : Object { var r = new ResourceRequest { asset = Load<T>(path) }; r.Complete(); return r; }
        public static ResourceRequest LoadAsync(string path, Type type) { var r = new ResourceRequest { asset = Load(path, type) }; r.Complete(); return r; }
        public static AsyncOperation UnloadUnusedAssets() { var op = new AsyncOperation(); op.Complete(); return op; }
        public static void UnloadAsset(Object asset) { }
        public static T[] FindObjectsOfTypeAll<T>() where T : Object => Object.FindObjectsOfType<T>(true);
        public static Object[] FindObjectsOfTypeAll(Type type) => Object.FindObjectsOfType(type, true);
    }

    // ---- Editor-only helpers that exist in player builds as no-ops ----

    public static class Gizmos
    {
        public static Color color { get; set; } = Color.white;
        public static Matrix4x4 matrix { get; set; } = Matrix4x4.identity;
        public static void DrawLine(Vector3 from, Vector3 to) { }
        public static void DrawRay(Vector3 from, Vector3 direction) { }
        public static void DrawSphere(Vector3 center, float radius) { }
        public static void DrawWireSphere(Vector3 center, float radius) { }
        public static void DrawCube(Vector3 center, Vector3 size) { }
        public static void DrawWireCube(Vector3 center, Vector3 size) { }
        public static void DrawIcon(Vector3 center, string name) { }
    }

    // ---- Renderers, materials, lights ----

    public enum LightType { Spot, Directional, Point, Area }
    public enum LightShadows { None, Hard, Soft }
    public enum ShadowCastingMode { Off, On, TwoSided, ShadowsOnly }

    public partial class Renderer : Component
    {
        Godot.GeometryInstance3D Geo
        {
            get
            {
                if (gameObject.node is Godot.GeometryInstance3D g) return g;
                foreach (var ch in gameObject.node.GetChildren()) if (ch is Godot.GeometryInstance3D cg) return cg;
                return null;
            }
        }
        Material[] cache;
        public bool enabled { get => Geo != null && Geo.Visible; set { if (Geo != null) Geo.Visible = value; } }
        public bool isVisible => Geo != null && Geo.IsVisibleInTree();
        public bool isPartOfStaticBatch => false;
        public int staticBatchIndex => 0;
        public ShadowCastingMode shadowCastingMode
        {
            get => Geo == null ? ShadowCastingMode.On : Geo.CastShadow == Godot.GeometryInstance3D.ShadowCastingSetting.Off ? ShadowCastingMode.Off : Geo.CastShadow == Godot.GeometryInstance3D.ShadowCastingSetting.ShadowsOnly ? ShadowCastingMode.ShadowsOnly : Geo.CastShadow == Godot.GeometryInstance3D.ShadowCastingSetting.DoubleSided ? ShadowCastingMode.TwoSided : ShadowCastingMode.On;
            set
            {
                if (Geo == null) return;
                Geo.CastShadow = value == ShadowCastingMode.Off ? Godot.GeometryInstance3D.ShadowCastingSetting.Off : value == ShadowCastingMode.ShadowsOnly ? Godot.GeometryInstance3D.ShadowCastingSetting.ShadowsOnly : value == ShadowCastingMode.TwoSided ? Godot.GeometryInstance3D.ShadowCastingSetting.DoubleSided : Godot.GeometryInstance3D.ShadowCastingSetting.On;
            }
        }
        public bool receiveShadows { get; set; } = true;
        public int sortingOrder { get; set; }
        public string sortingLayerName { get; set; } = "Default";
        public Bounds bounds
        {
            get
            {
                var g = Geo;
                if (g == null) return new Bounds(transform.position, Vector3.zero);
                var a = g.GetAabb();
                var xf = g.GlobalTransform;
                var c = xf * (a.Position + a.Size * 0.5f);
                // The box of the eight transformed corners.
                var min = new Godot.Vector3(float.MaxValue, float.MaxValue, float.MaxValue);
                var max = new Godot.Vector3(float.MinValue, float.MinValue, float.MinValue);
                for (int i = 0; i < 8; i++)
                {
                    var p = xf * (a.Position + new Godot.Vector3((i & 1) * a.Size.X, ((i >> 1) & 1) * a.Size.Y, ((i >> 2) & 1) * a.Size.Z));
                    min = new Godot.Vector3(Mathf.Min(min.X, p.X), Mathf.Min(min.Y, p.Y), Mathf.Min(min.Z, p.Z));
                    max = new Godot.Vector3(Mathf.Max(max.X, p.X), Mathf.Max(max.Y, p.Y), Mathf.Max(max.Z, p.Z));
                }
                return new Bounds(UnityConvert.ToUnity((min + max) * 0.5f), new Vector3(max.X - min.X, max.Y - min.Y, max.Z - min.Z));
            }
        }
        public Material material
        {
            get => materials.Length > 0 ? materials[0] : null;
            set { if (Geo is Godot.MeshInstance3D mi && value != null) { mi.SetSurfaceOverrideMaterial(0, value.native); cache = null; } else if (Geo != null && value != null) Geo.MaterialOverride = value.native; }
        }
        public Material sharedMaterial { get => material; set => material = value; }
        public Material[] materials
        {
            get
            {
                if (cache != null) return cache;
                var list = new List<Material>();
                if (Geo is Godot.MeshInstance3D mi)
                    for (int i = 0; i < mi.GetSurfaceOverrideMaterialCount(); i++)
                    {
                        var m = mi.GetActiveMaterial(i);
                        if (m != null) list.Add(new Material { native = m, name = m.ResourceName });
                    }
                else if (Geo?.MaterialOverride != null) list.Add(new Material { native = Geo.MaterialOverride, name = Geo.MaterialOverride.ResourceName });
                return cache = list.ToArray();
            }
            set { if (value != null && value.Length > 0) material = value[0]; }
        }
        public Material[] sharedMaterials { get => materials; set => materials = value; }
        public Vector3 localToWorldMatrixPosition => transform.position;
        public void SetPropertyBlock(MaterialPropertyBlock block) { }
        public void GetPropertyBlock(MaterialPropertyBlock block) { }
    }
    public class MeshRenderer : Renderer
    {
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(MeshRenderer), go =>
            go.node is Godot.MeshInstance3D ? new MeshRenderer() : null);
    }
    public partial class SkinnedMeshRenderer : Renderer { public Bounds localBounds { get; set; } public bool updateWhenOffscreen { get; set; } }
    public class MaterialPropertyBlock
    {
        public MaterialPropertyBlock() { UnityStub.NoOp("MaterialPropertyBlock"); }
        public void SetColor(string name, Color value) { }
        public void SetFloat(string name, float value) { }
        public void SetVector(string name, Vector4 value) { }
        public void SetColor(int id, Color value) { }
        public void SetFloat(int id, float value) { }
        public void SetInt(int id, int value) { }
        public void SetInt(string name, int value) { }
        public void SetVector(int id, Vector4 value) { }
        public void SetTexture(int id, Texture value) { }
        public void SetTexture(string name, Texture value) { }
        public void SetMatrix(int id, Matrix4x4 value) { }
        public bool HasProperty(int id) => false;
        public bool HasProperty(string name) => false;
        public bool isEmpty => true;
        public void Clear() { }
    }

    public class Light : Behaviour
    {
        Godot.Light3D L
        {
            get
            {
                if (gameObject.node is Godot.Light3D l) return l;
                foreach (var ch in gameObject.node.GetChildren()) if (ch is Godot.Light3D cl) return cl;
                return null;
            }
        }
        public new bool enabled { get => L != null && L.Visible; set { if (L != null) L.Visible = value; } }
        public float intensity { get => L?.LightEnergy ?? 1f; set { if (L != null) L.LightEnergy = value; } }
        public Color color { get => L == null ? Color.white : new Color(L.LightColor.R, L.LightColor.G, L.LightColor.B, L.LightColor.A); set { if (L != null) L.LightColor = new Godot.Color(value.r, value.g, value.b, value.a); } }
        public float range
        {
            get => L is Godot.OmniLight3D o ? o.OmniRange : L is Godot.SpotLight3D s ? s.SpotRange : 0f;
            set { if (L is Godot.OmniLight3D o) o.OmniRange = value; else if (L is Godot.SpotLight3D s) s.SpotRange = value; }
        }
        public float spotAngle { get => L is Godot.SpotLight3D s ? s.SpotAngle * 2f : 0f; set { if (L is Godot.SpotLight3D s) s.SpotAngle = value * 0.5f; } }
        public LightType type => L is Godot.DirectionalLight3D ? LightType.Directional : L is Godot.SpotLight3D ? LightType.Spot : LightType.Point;
        public LightShadows shadows { get => L != null && L.ShadowEnabled ? LightShadows.Soft : LightShadows.None; set { if (L != null) L.ShadowEnabled = value != LightShadows.None; } }
        public float shadowStrength { get => 1f; set { } }
        public int cullingMask { get; set; } = -1;
    }

    // Material parameters by their Unity (built-in / URP / HDRP) names, mapped onto the Godot material.
    public partial class Material
    {
        static string Canon(string name) => name.TrimStart('_').ToLowerInvariant();
        public bool HasProperty(string name)
        {
            if (native is Godot.ShaderMaterial sm) return sm.Shader != null && sm.Shader.GetShaderUniformList().Any(u => u.AsGodotDictionary()["name"].AsString() == name);
            switch (Canon(name)) { case "color": case "basecolor": case "maintex": case "basemap": case "metallic": case "glossiness": case "smoothness": case "emissioncolor": return true; }
            return false;
        }
        public void SetColor(string name, Color c)
        {
            var gc = new Godot.Color(c.r, c.g, c.b, c.a);
            if (native is Godot.ShaderMaterial sm) { sm.SetShaderParameter(name, gc); return; }
            if (native is Godot.BaseMaterial3D b)
                switch (Canon(name))
                {
                    case "color": case "basecolor": b.AlbedoColor = gc; break;
                    case "emissioncolor": b.EmissionEnabled = true; b.Emission = gc; break;
                }
        }
        public Color GetColor(string name)
        {
            if (native is Godot.ShaderMaterial sm) { var v = sm.GetShaderParameter(name); return v.VariantType == Godot.Variant.Type.Color ? new Color(v.AsColor().R, v.AsColor().G, v.AsColor().B, v.AsColor().A) : Color.white; }
            if (native is Godot.BaseMaterial3D b)
                switch (Canon(name))
                {
                    case "emissioncolor": return new Color(b.Emission.R, b.Emission.G, b.Emission.B, b.Emission.A);
                    default: return color;
                }
            return Color.white;
        }
        public void SetFloat(string name, float value)
        {
            if (native is Godot.ShaderMaterial sm) { sm.SetShaderParameter(name, value); return; }
            if (native is Godot.BaseMaterial3D b)
                switch (Canon(name))
                {
                    case "metallic": b.Metallic = value; break;
                    case "glossiness": case "smoothness": b.Roughness = 1f - value; break;
                    case "cutoff": b.AlphaScissorThreshold = value; break;
                }
        }
        public void SetInt(string name, int value) => SetFloat(name, value);
        public float GetFloat(string name)
        {
            if (native is Godot.ShaderMaterial sm) { var v = sm.GetShaderParameter(name); return v.VariantType == Godot.Variant.Type.Float ? (float)v.AsDouble() : 0f; }
            if (native is Godot.BaseMaterial3D b)
                switch (Canon(name)) { case "metallic": return b.Metallic; case "glossiness": case "smoothness": return 1f - b.Roughness; }
            return 0f;
        }
        public void SetTexture(string name, Texture t)
        {
            if (native is Godot.ShaderMaterial sm) { sm.SetShaderParameter(name, t?.native); return; }
            if (native is Godot.BaseMaterial3D b) switch (Canon(name)) { case "maintex": case "basemap": b.AlbedoTexture = t?.native; break; }
        }
        public Texture mainTexture
        {
            get => native is Godot.BaseMaterial3D b && b.AlbedoTexture != null ? new Texture2D { native = b.AlbedoTexture } : null;
            set { if (native is Godot.BaseMaterial3D b) b.AlbedoTexture = value?.native; }
        }
        public void EnableKeyword(string keyword) { }
        public void DisableKeyword(string keyword) { }
        public int renderQueue { get; set; } = 2000;
    }

    public class TextMesh : Component
    {
        Godot.Label3D L => gameObject.node as Godot.Label3D ?? gameObject.node.GetChildren().OfType<Godot.Label3D>().FirstOrDefault();
        public string text { get => L?.Text ?? ""; set { if (L != null) L.Text = value; } }
        public int fontSize { get => L?.FontSize ?? 0; set { if (L != null) L.FontSize = value; } }
        public Color color { get => L == null ? Color.white : new Color(L.Modulate.R, L.Modulate.G, L.Modulate.B, L.Modulate.A); set { if (L != null) L.Modulate = new Godot.Color(value.r, value.g, value.b, value.a); } }
    }

    // ---- CharacterController ----

    public class ControllerColliderHit
    {
        public Collider collider { get; internal set; }
        public GameObject gameObject => collider?.gameObject;
        public Vector3 point { get; internal set; }
        public Vector3 normal { get; internal set; }
        public Vector3 moveDirection { get; internal set; }
        public float moveLength { get; internal set; }
    }

    public struct ContactPoint
    {
        public Vector3 point { get; internal set; }
        public Vector3 normal { get; internal set; }
        public Collider thisCollider { get; internal set; }
        public Collider otherCollider { get; internal set; }
        public float separation { get; internal set; }
    }

    [Flags] public enum CollisionFlags { None = 0, Sides = 1, Above = 2, Below = 4 }

    public class CharacterController : Collider
    {
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register()
        {
            GameObject.RegisterBuiltin(typeof(CharacterController), go => go.node is Godot.CharacterBody3D ? new CharacterController() : null);
            GameObject.RegisterBuiltin(typeof(Renderer), go => go.node is Godot.GeometryInstance3D || go.node.GetChildren().Any(c => c is Godot.GeometryInstance3D) ? (go.node is Godot.MeshInstance3D mi && mi.Skin != null ? new SkinnedMeshRenderer() : (Component)new MeshRenderer()) : null);
            GameObject.RegisterBuiltin(typeof(Light), go => go.node is Godot.Light3D || go.node.GetChildren().Any(c => c is Godot.Light3D) ? new Light() : null);
            GameObject.RegisterBuiltin(typeof(TextMesh), go => go.node is Godot.Label3D || go.node.GetChildren().Any(c => c is Godot.Label3D) ? new TextMesh() : null);
        }

        Godot.CharacterBody3D B => gameObject.node as Godot.CharacterBody3D;
        float fall;
        public CollisionFlags collisionFlags { get; private set; }
        public bool isGrounded => B != null && B.IsOnFloor();
        public Vector3 velocity => B == null ? Vector3.zero : UnityConvert.ToUnity(B.Velocity);
        public float slopeLimit { get => B == null ? 45f : Mathf.Rad2Deg * B.FloorMaxAngle; set { if (B != null) B.FloorMaxAngle = value * Mathf.Deg2Rad; } }
        public float stepOffset { get => B != null && B.HasMeta("unity_step_offset") ? (float)B.GetMeta("unity_step_offset").AsDouble() : 0.3f; set { if (B != null) B.SetMeta("unity_step_offset", value); } }
        public float skinWidth { get => B?.SafeMargin ?? 0.08f; set { if (B != null) B.SafeMargin = value; } }
        public float height { get; set; } = 2f;
        public float radius { get; set; } = 0.5f;
        public Vector3 center { get; set; }
        public bool detectCollisions { get; set; } = true;
        public float minMoveDistance { get; set; } = 0.001f;
        public bool enableOverlapRecovery { get; set; } = true;

        // Moves by the motion (a displacement, not a speed) and slides along what it hits.
        public CollisionFlags Move(Vector3 motion)
        {
            collisionFlags = CollisionFlags.None;
            var b = B;
            if (b == null) { transform.position += motion; return collisionFlags; }
            var col = b.MoveAndCollide(UnityConvert.ToGodot(motion));
            // Slide along the first hit once for the rest of the motion, as the character controller does.
            if (col != null)
            {
                var n = col.GetNormal();
                var rest = col.GetRemainder().Slide(n);
                if (rest.LengthSquared() > 1e-8f) b.MoveAndCollide(rest);
                if (n.Y > 0.7f) collisionFlags |= CollisionFlags.Below; else if (n.Y < -0.7f) collisionFlags |= CollisionFlags.Above; else collisionFlags |= CollisionFlags.Sides;
            }
            // Ground contact after the move (also when the downward motion was zero).
            var probe = b.MoveAndCollide(new Godot.Vector3(0, -0.01f, 0), true);
            if (probe != null && probe.GetNormal().Y > 0.7f) collisionFlags |= CollisionFlags.Below;
            return collisionFlags;
        }

        // Moves with a speed in units per second; gravity is applied by the call, like in Unity.
        public bool SimpleMove(Vector3 speed)
        {
            float dt = Time.deltaTime;
            fall = isGrounded ? 0f : fall + Physics.gravity.y * dt;
            Move((new Vector3(speed.x, 0f, speed.z) + new Vector3(0f, fall, 0f)) * dt);
            return isGrounded;
        }
    }
}

namespace UnityEngine.Profiling
{
    public static class Profiler
    {
        public static void BeginSample(string name) { }
        public static void EndSample() { }
        public static void BeginThreadProfiling(string threadGroupName, string threadName) { }
        public static void EndThreadProfiling() { }
        public static bool enabled { get; set; }
        public static long GetTotalAllocatedMemoryLong() => 0;
        public static long GetMonoUsedSizeLong() => GC.GetTotalMemory(false);
        public static long GetTotalReservedMemoryLong() => 0;
        public static long GetTotalUnusedReservedMemoryLong() => 0;
    }
    public class CustomSampler { public static CustomSampler Create(string name) => new CustomSampler(); public void Begin() { } public void End() { } }
}

namespace UnityEngine.EventSystems
{
    public interface IEventSystemHandler { }
    public class BaseEventData { public BaseEventData() { } public BaseEventData(EventSystem eventSystem) { } public bool used { get; set; } public void Use() => used = true; public GameObject selectedObject => null; }
    public class AxisEventData : BaseEventData { public Vector2 moveVector { get; set; } public MoveDirection moveDir { get; set; } }
    public enum MoveDirection { Left, Up, Right, Down, None }
    public interface IBeginDragHandler : IEventSystemHandler { void OnBeginDrag(PointerEventData eventData); }
    public interface IDragHandler : IEventSystemHandler { void OnDrag(PointerEventData eventData); }
    public interface IEndDragHandler : IEventSystemHandler { void OnEndDrag(PointerEventData eventData); }
    public interface IInitializePotentialDragHandler : IEventSystemHandler { void OnInitializePotentialDrag(PointerEventData eventData); }
    public interface IDropHandler : IEventSystemHandler { void OnDrop(PointerEventData eventData); }
    public interface IScrollHandler : IEventSystemHandler { void OnScroll(PointerEventData eventData); }
    public interface ISelectHandler : IEventSystemHandler { void OnSelect(BaseEventData eventData); }
    public interface IDeselectHandler : IEventSystemHandler { void OnDeselect(BaseEventData eventData); }
    public interface IUpdateSelectedHandler : IEventSystemHandler { void OnUpdateSelected(BaseEventData eventData); }
    public interface IMoveHandler : IEventSystemHandler { void OnMove(AxisEventData eventData); }
    public interface ISubmitHandler : IEventSystemHandler { void OnSubmit(BaseEventData eventData); }
    public interface ICancelHandler : IEventSystemHandler { void OnCancel(BaseEventData eventData); }

    // Base class of uGUI components written as scripts (Selectable and friends derive from it in Unity).
    public abstract class UIBehaviour : MonoBehaviour
    {
        protected virtual void OnRectTransformDimensionsChange() { }
        protected virtual void OnDidApplyAnimationProperties() { }
        public virtual bool IsActive() => isActiveAndEnabled;
        public bool IsDestroyed() => !gameObject.IsAlive();
    }
}
