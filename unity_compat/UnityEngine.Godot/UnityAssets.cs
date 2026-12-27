using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;

namespace UnityEngine
{
    // Asset objects that scripts keep in serialized fields. They wrap the Godot resource the importer produced.
    public class Texture : Object
    {
        internal Godot.Texture2D native;
        public int width => native?.GetWidth() ?? 0;
        public int height => native?.GetHeight() ?? 0;
    }
    public class Texture2D : Texture { }

    public class Sprite : Object
    {
        internal Godot.Texture2D native; // The sprite's own picture: the whole texture or a region of a sheet.
        internal Godot.Texture2D sheet; // The whole texture when the sprite is a region of a sheet.
        internal Godot.Vector2 pivotFraction = new Godot.Vector2(0.5f, 0.5f); // Unity's pivot, origin bottom-left.
        float ppu = Convert.PixelsPerUnit;
        public Texture2D texture => new Texture2D { native = sheet ?? native, name = name };
        public float pixelsPerUnit { get => ppu; internal set => ppu = value; }
        public Vector2 pivot => new Vector2(pivotFraction.X * (native?.GetWidth() ?? 0), pivotFraction.Y * (native?.GetHeight() ?? 0));
        public Vector2 size => new Vector2((native?.GetWidth() ?? 0) / pixelsPerUnit, (native?.GetHeight() ?? 0) / pixelsPerUnit);
    }

    public class AudioClip : Object
    {
        internal Godot.AudioStream native;
        public float length => native != null ? (float)native.GetLength() : 0f;
    }

    public class Material : Object
    {
        internal Godot.Material native;
        public Color color
        {
            get => native is Godot.BaseMaterial3D b ? new Color(b.AlbedoColor.R, b.AlbedoColor.G, b.AlbedoColor.B, b.AlbedoColor.A) : Color.white;
            set { if (native is Godot.BaseMaterial3D b) b.AlbedoColor = new Godot.Color(value.r, value.g, value.b, value.a); }
        }
    }

    // A ScriptableObject asset (.asset): one shared instance per file, fields injected from the imported data.
    public class ScriptableObject : Object
    {
        public static T CreateInstance<T>() where T : ScriptableObject, new() => new T();
        public static ScriptableObject CreateInstance(Type t) => (ScriptableObject)Activator.CreateInstance(t);
    }

    public static class UnityAssets
    {
        static readonly Dictionary<(string, Type), object> cache = new Dictionary<(string, Type), object>();

        // Loads an imported asset for a field of the given type; null when it is missing or the type is not supported.
        internal static object Load(string path, Type fieldType, Godot.Collections.Dictionary reference = null)
        {
            long id = reference != null && reference.ContainsKey("id") ? (long)reference["id"] : 0;
            if (cache.TryGetValue((path + "#" + id, fieldType), out var hit)) return hit;
            object result = null;
            try { result = LoadNew(path, fieldType, reference); }
            catch (Exception e) { Debug.LogWarning($"Asset {path} could not be loaded: {e.Message}"); }
            cache[(path + "#" + id, fieldType)] = result;
            return result;
        }

        static object LoadNew(string path, Type t, Godot.Collections.Dictionary reference)
        {
            string name = System.IO.Path.GetFileNameWithoutExtension(path);
            if (!Godot.ResourceLoader.Exists(path)) { Debug.LogWarning($"Asset {path} not found."); return null; }
            var res = Godot.ResourceLoader.Load(path);
            if (typeof(ScriptableObject).IsAssignableFrom(t) || (res.HasMeta("unity_asset") && path.EndsWith(".asset")))
                return LoadScriptable(res, t, name);
            if (t == typeof(Sprite)) return res is Godot.Texture2D st ? MakeSprite(st, name, reference) : null;
            if (typeof(Texture).IsAssignableFrom(t)) return res is Godot.Texture2D tt ? new Texture2D { native = tt, name = name } : null;
            if (t == typeof(AudioClip)) return res is Godot.AudioStream a ? new AudioClip { native = a, name = name } : null;
            if (t == typeof(Material)) return res is Godot.Material m ? new Material { native = m, name = name } : null;
            if (t == typeof(Object))
            {
                if (res is Godot.Texture2D) return new Texture2D { native = (Godot.Texture2D)res, name = name };
                if (res is Godot.AudioStream) return new AudioClip { native = (Godot.AudioStream)res, name = name };
                if (res is Godot.Material) return new Material { native = (Godot.Material)res, name = name };
            }
            Debug.LogWarning($"Asset reference {path} for a field of type {t.Name} is not supported yet.");
            return null;
        }

        // A sprite of a multiple-sprite texture is a region of it (rect in Unity's bottom-left origin, see UnityAsset::sprite_data).
        internal static Sprite MakeSprite(Godot.Texture2D tex, string name, Godot.Collections.Dictionary reference)
        {
            var sprite = new Sprite { native = tex, name = name };
            if (reference != null && reference.ContainsKey("sprite"))
            {
                var data = (Godot.Collections.Dictionary)reference["sprite"];
                var r = (Godot.Collections.Array)data["rect"];
                float x = (float)(double)r[0], y = (float)(double)r[1], w = (float)(double)r[2], h = (float)(double)r[3];
                var pv = (Godot.Collections.Array)data["pivot"];
                sprite.sheet = tex;
                sprite.native = new Godot.AtlasTexture { Atlas = tex, Region = new Godot.Rect2(x, tex.GetHeight() - (y + h), w, h) };
                sprite.pivotFraction = new Godot.Vector2((float)(double)pv[0], (float)(double)pv[1]);
                sprite.pixelsPerUnit = (float)(double)data["ppu"];
                sprite.name = (string)data["name"];
            }
            return sprite;
        }

        static object LoadScriptable(Godot.Resource res, Type fieldType, string name)
        {
            if (!res.HasMeta("unity_asset")) return null;
            var data = (Godot.Collections.Dictionary)res.GetMeta("unity_asset");
            var script = data.ContainsKey("script") ? (string)data["script"] : "";
            var type = FindScriptableType(script) ?? (fieldType.IsAbstract || fieldType == typeof(ScriptableObject) ? null : fieldType);
            if (type == null) { Debug.LogWarning($"ScriptableObject {name} has no compiled script class ({script})."); return null; }
            var so = (ScriptableObject)Activator.CreateInstance(type);
            so.name = data.ContainsKey("name") ? (string)data["name"] : name;
            if (data.ContainsKey("fields")) UnityScripts.InjectFields(so, (Godot.Collections.Dictionary)data["fields"], null);
            return so;
        }

        static Type FindScriptableType(string scriptPath)
        {
            if (string.IsNullOrEmpty(scriptPath)) return null;
            var name = System.IO.Path.GetFileNameWithoutExtension(scriptPath);
            foreach (var asm in AppDomain.CurrentDomain.GetAssemblies())
            {
                Type[] types;
                try { types = asm.GetTypes(); } catch (ReflectionTypeLoadException e) { types = e.Types.Where(x => x != null).ToArray(); }
                foreach (var t in types)
                    if (t.Name == name && typeof(ScriptableObject).IsAssignableFrom(t) && !t.IsAbstract) return t;
            }
            return null;
        }
    }

    public class SpriteRenderer : Component
    {
        Godot.Sprite2D Node => gameObject.Node as Godot.Sprite2D ?? gameObject.Node.GetChildren().OfType<Godot.Sprite2D>().FirstOrDefault();
        public bool enabled { get => Node?.Visible ?? false; set { if (Node != null) Node.Visible = value; } }
        public Sprite sprite
        {
            get => Node?.Texture != null ? new Sprite { native = Node.Texture, name = Node.Texture.ResourceName } : null;
            set
            {
                if (Node == null) return;
                Node.Texture = value?.native;
                if (value?.native != null)
                    Node.Offset = new Godot.Vector2((0.5f - value.pivotFraction.X) * value.native.GetWidth(), (value.pivotFraction.Y - 0.5f) * value.native.GetHeight());
            }
        }
        public Color color
        {
            get { var c = Node?.Modulate ?? Godot.Colors.White; return new Color(c.R, c.G, c.B, c.A); }
            set { if (Node != null) Node.Modulate = new Godot.Color(value.r, value.g, value.b, value.a); }
        }
        public bool flipX { get => Node?.FlipH ?? false; set { if (Node != null) Node.FlipH = value; } }
        public bool flipY { get => Node?.FlipV ?? false; set { if (Node != null) Node.FlipV = value; } }
        public int sortingOrder
        {
            get => Node != null && Node.Get("order_in_layer").VariantType == Godot.Variant.Type.Int ? (int)Node.Get("order_in_layer") : 0;
            set { if (Node != null) Node.Set("order_in_layer", value); }
        }

        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(SpriteRenderer), go =>
            go.Node is Godot.Sprite2D || go.Node.GetChildren().OfType<Godot.Sprite2D>().Any() ? new SpriteRenderer() : null);
    }

    // The Godot player (AudioStreamPlayer, 2D or 3D) on the object, or below it.
    public class AudioSource : Component
    {
        Godot.Node Player => gameObject.Node is Godot.AudioStreamPlayer || gameObject.Node is Godot.AudioStreamPlayer2D || gameObject.Node is Godot.AudioStreamPlayer3D
            ? gameObject.Node
            : gameObject.Node.GetChildren().FirstOrDefault(c => c is Godot.AudioStreamPlayer || c is Godot.AudioStreamPlayer2D || c is Godot.AudioStreamPlayer3D);

        T Get<T>(string prop) => (T)(object)Player.Get(prop).Obj;
        Godot.AudioStream Stream { get => (Godot.AudioStream)Player.Get("stream").Obj; set => Player.Set("stream", value); }

        public AudioClip clip
        {
            get => Player != null && Stream != null ? new AudioClip { native = Stream, name = Stream.ResourceName } : null;
            set { if (Player != null) Stream = value?.native; }
        }
        public bool isPlaying => Player != null && (bool)Player.Get("playing");
        public bool loop { get; set; }
        public bool playOnAwake { get; set; } = true;
        public bool mute { get; set; }
        public float volume
        {
            get => Player == null ? 1f : Mathf.Pow(10f, (float)(double)Player.Get("volume_db") / 20f);
            set { if (Player != null) Player.Set("volume_db", value <= 0.0001f ? -80f : 20f * Mathf.Log10(value)); }
        }
        public float pitch
        {
            get => Player == null ? 1f : (float)(double)Player.Get("pitch_scale");
            set { if (Player != null) Player.Set("pitch_scale", value); }
        }
        public float time
        {
            get => Player == null ? 0f : (float)(double)Player.Call("get_playback_position");
        }

        void ApplyLoop()
        {
            var st = Stream;
            if (st == null) return;
            foreach (var p in st.GetPropertyList())
            {
                var pname = (string)p["name"];
                if (pname == "loop") st.Set("loop", loop);
                else if (pname == "loop_mode") st.Set("loop_mode", loop ? 1 : 0); // Disabled / Forward
            }
        }
        public void Play() { if (Player == null || mute) return; ApplyLoop(); Player.Call("play"); }
        public void Stop() { Player?.Call("stop"); }
        public void Pause() { Player?.Set("stream_paused", true); }
        public void UnPause() { Player?.Set("stream_paused", false); }
        public void PlayOneShot(AudioClip c, float volumeScale = 1f)
        {
            if (c?.native == null || mute) return;
            var p = new Godot.AudioStreamPlayer { Stream = c.native, VolumeDb = volumeScale <= 0.0001f ? -80f : 20f * Mathf.Log10(volumeScale * volume), Autoplay = false };
            p.Finished += p.QueueFree;
            UnityRuntime.AddToScene(p);
            p.CallDeferred("play");
        }
        public static void PlayClipAtPoint(AudioClip c, Vector3 position, float volume = 1f)
        {
            if (c?.native == null) return;
            var p = new Godot.AudioStreamPlayer3D { Stream = c.native, VolumeDb = volume <= 0.0001f ? -80f : 20f * Mathf.Log10(volume), Position = Convert.ToGodot(position) };
            p.Finished += p.QueueFree;
            UnityRuntime.AddToScene(p);
            p.CallDeferred("play");
        }

        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(AudioSource), go =>
        {
            var n = go.Node;
            return n is Godot.AudioStreamPlayer || n is Godot.AudioStreamPlayer2D || n is Godot.AudioStreamPlayer3D
                   || n.GetChildren().Any(c => c is Godot.AudioStreamPlayer || c is Godot.AudioStreamPlayer2D || c is Godot.AudioStreamPlayer3D) ? new AudioSource() : null;
        });
    }
}

namespace UnityEngine.SceneManagement
{
    public enum LoadSceneMode { Single, Additive }

    public struct Scene
    {
        public string name { get; internal set; }
        public string path { get; internal set; }
        public int buildIndex { get; internal set; }
        public bool isLoaded { get; internal set; }
        public bool IsValid() => path != null;
    }

    public class AsyncOperation
    {
        public bool isDone { get; internal set; }
        public float progress => isDone ? 1f : 0.9f;
        public bool allowSceneActivation { get; set; } = true;
    }

    public static class SceneManager
    {
        public static event Action<Scene, LoadSceneMode> sceneLoaded;
        public static event Action<Scene> sceneUnloaded;

        static string[] BuildScenes
        {
            get
            {
                if (!Godot.ProjectSettings.HasSetting("unity_import/build_scenes")) return Array.Empty<string>();
                return (string[])Godot.ProjectSettings.GetSetting("unity_import/build_scenes").AsStringArray();
            }
        }
        public static int sceneCountInBuildSettings => BuildScenes.Length;

        static string Resolve(string name)
        {
            foreach (var p in BuildScenes)
                if (p == name || System.IO.Path.GetFileNameWithoutExtension(p) == name || p == "res://" + name || p == "res://" + name + ".unity") return p;
            return null;
        }

        static Scene Describe(string path) => new Scene
        {
            path = path, name = path == null ? "" : System.IO.Path.GetFileNameWithoutExtension(path),
            buildIndex = Array.IndexOf(BuildScenes, path), isLoaded = true,
        };

        public static Scene GetActiveScene() => Describe(UnityRuntime.Tree?.CurrentScene?.SceneFilePath);
        public static Scene GetSceneByName(string name) => Describe(Resolve(name));
        public static Scene GetSceneByBuildIndex(int i) => Describe(i >= 0 && i < BuildScenes.Length ? BuildScenes[i] : null);

        public static void LoadScene(string name, LoadSceneMode mode = LoadSceneMode.Single) => Load(Resolve(name), name, mode);
        public static void LoadScene(int buildIndex, LoadSceneMode mode = LoadSceneMode.Single) =>
            Load(buildIndex >= 0 && buildIndex < BuildScenes.Length ? BuildScenes[buildIndex] : null, "build index " + buildIndex, mode);
        public static AsyncOperation LoadSceneAsync(string name, LoadSceneMode mode = LoadSceneMode.Single) { var op = new AsyncOperation(); LoadScene(name, mode); op.isDone = true; return op; }
        public static AsyncOperation LoadSceneAsync(int buildIndex, LoadSceneMode mode = LoadSceneMode.Single) { var op = new AsyncOperation(); LoadScene(buildIndex, mode); op.isDone = true; return op; }

        static void Load(string path, string what, LoadSceneMode mode)
        {
            if (path == null) { Debug.LogError($"Scene '{what}' couldn't be loaded because it has not been added to the build settings."); return; }
            var tree = UnityRuntime.Tree;
            if (tree == null) return;
            var old = tree.CurrentScene?.SceneFilePath;
            if (mode == LoadSceneMode.Single)
            {
                if (old != null) sceneUnloaded?.Invoke(Describe(old));
                Time.timeScale = 1f;
                tree.CallDeferred(Godot.SceneTree.MethodName.ChangeSceneToFile, path);
            }
            else
            {
                var packed = Godot.ResourceLoader.Load<Godot.PackedScene>(path);
                UnityRuntime.AddToScene(packed.Instantiate());
            }
            tree.ProcessFrame += NotifyOnce(Describe(path), mode);
        }

        static Action NotifyOnce(Scene scene, LoadSceneMode mode)
        {
            int frames = 0;
            Action a = null;
            a = () =>
            {
                if (++frames < 2) return;
                UnityRuntime.Tree.ProcessFrame -= a;
                UnityScripts.FlushNow();
                sceneLoaded?.Invoke(scene, mode);
            };
            return a;
        }
    }
}
