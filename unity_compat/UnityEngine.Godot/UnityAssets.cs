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
        public virtual int width { get => native?.GetWidth() ?? 0; set { } }
        public virtual int height { get => native?.GetHeight() ?? 0; set { } }
        public FilterMode filterMode { get; set; } = FilterMode.Bilinear;
        public TextureWrapMode wrapMode { get; set; } = TextureWrapMode.Repeat;
        public int anisoLevel { get; set; } = 1;
        public Vector2 texelSize => new Vector2(width > 0 ? 1f / width : 0f, height > 0 ? 1f / height : 0f);
    }
    public enum FilterMode { Point, Bilinear, Trilinear }
    public enum TextureWrapMode { Repeat, Clamp, Mirror, MirrorOnce }
    public enum TextureFormat
    {
        Alpha8 = 1, ARGB4444 = 2, RGB24 = 3, RGBA32 = 4, ARGB32 = 5, RGB565 = 7, R16 = 9, DXT1 = 10, DXT5 = 12, RGBA4444 = 13, BGRA32 = 14,
        RHalf = 15, RGHalf = 16, RGBAHalf = 17, RFloat = 18, RGFloat = 19, RGBAFloat = 20, R8 = 63,
    }
    public enum RenderTextureFormat { ARGB32, Depth, ARGBHalf, Shadowmap, RGB565, ARGB4444, ARGB1555, Default, ARGB2101010, DefaultHDR, ARGB64, ARGBFloat, RGFloat, RGHalf, RFloat, RHalf, R8, ARGBInt, RGInt, RInt, BGRA32, RGB111110Float = 22, RG32, RGBAUShort, RG16, BGRA10101010_XR, BGR101010_XR, R16 }

    // A picture in memory (Godot.Image). Unity's y axis points up, so row 0 of the Unity API is the bottom row of the image.
    public class Texture2D : Texture
    {
        Godot.Image image;
        public Texture2D() { }
        public Texture2D(int width, int height) : this(width, height, TextureFormat.RGBA32, true) { }
        public Texture2D(int width, int height, TextureFormat format, bool mipChain) { Create(width, height, format); }
        public Texture2D(int width, int height, TextureFormat format, bool mipChain, bool linear) { Create(width, height, format); }
        public TextureFormat format { get; private set; } = TextureFormat.RGBA32;
        public bool isReadable => true;
        void Create(int w, int h, TextureFormat f)
        {
            format = f;
            image = Godot.Image.CreateEmpty(Mathf.Max(1, w), Mathf.Max(1, h), false, f == TextureFormat.RGB24 ? Godot.Image.Format.Rgb8 : f == TextureFormat.RFloat ? Godot.Image.Format.Rf : Godot.Image.Format.Rgba8);
            Apply();
        }
        Godot.Image Img
        {
            get
            {
                if (image == null && native != null) { image = native.GetImage(); if (image != null && image.IsCompressed()) image.Decompress(); }
                return image;
            }
        }
        public override int width { get => Img?.GetWidth() ?? 0; set { } }
        public override int height { get => Img?.GetHeight() ?? 0; set { } }
        int Row(int y) => Img.GetHeight() - 1 - y;
        public Color GetPixel(int x, int y) { var c = Img.GetPixel(x, Row(y)); return new Color(c.R, c.G, c.B, c.A); }
        public void SetPixel(int x, int y, Color c) => Img.SetPixel(x, Row(y), new Godot.Color(c.r, c.g, c.b, c.a));
        public Color GetPixelBilinear(float u, float v) => GetPixel(Mathf.Clamp((int)(u * width), 0, width - 1), Mathf.Clamp((int)(v * height), 0, height - 1));
        public Color[] GetPixels()
        {
            int w = width, h = height; var a = new Color[w * h];
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) a[y * w + x] = GetPixel(x, y);
            return a;
        }
        public Color32[] GetPixels32() { var c = GetPixels(); var a = new Color32[c.Length]; for (int i = 0; i < c.Length; i++) a[i] = c[i]; return a; }
        public void SetPixels(Color[] colors) { int w = width, h = height; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) SetPixel(x, y, colors[y * w + x]); }
        public void SetPixels32(Color32[] colors) { int w = width, h = height; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) SetPixel(x, y, colors[y * w + x]); }
        public void SetPixelData<T>(T[] data, int mipLevel) where T : struct { }
        public byte[] GetRawTextureData() => Img?.GetData() ?? new byte[0];
        public void LoadRawTextureData(byte[] data) { if (Img != null) image = Godot.Image.CreateFromData(width, height, false, Img.GetFormat(), data); }
        public void Apply(bool updateMipmaps = true, bool makeNoLongerReadable = false) { if (image != null) native = Godot.ImageTexture.CreateFromImage(image); }
        public bool Reinitialize(int width, int height) { Create(width, height, format); return true; }
        public bool Resize(int width, int height) { Create(width, height, format); return true; }
        public void ReadPixels(Rect source, int destX, int destY, bool recalculateMipMaps = true) { }
        public byte[] EncodeToPNG() => Img?.SavePngToBuffer() ?? new byte[0];
        public byte[] EncodeToJPG(int quality = 75) => Img?.SaveJpgToBuffer(quality / 100f) ?? new byte[0];
        public bool LoadImage(byte[] data, bool markNonReadable = false)
        {
            var i = new Godot.Image();
            if (i.LoadPngFromBuffer(data) != Godot.Error.Ok && i.LoadJpgFromBuffer(data) != Godot.Error.Ok) return false;
            image = i; Apply(); return true;
        }
        public static Texture2D whiteTexture { get { var t = new Texture2D(4, 4); var c = new Color[16]; for (int i = 0; i < 16; i++) c[i] = Color.white; t.SetPixels(c); t.Apply(); return t; } }
        public static Texture2D blackTexture { get { var t = new Texture2D(4, 4); var c = new Color[16]; for (int i = 0; i < 16; i++) c[i] = Color.black; t.SetPixels(c); t.Apply(); return t; } }
    }

    // Off-screen target. A camera whose targetTexture is set draws into a SubViewport (see Camera.targetTexture); the pictures that show this
    // texture (RawImage, materials) get that viewport's texture.
    public class RenderTexture : Texture
    {
        internal Godot.SubViewport viewport;
        internal readonly System.Collections.Generic.List<Godot.TextureRect> users = new System.Collections.Generic.List<Godot.TextureRect>();
        internal void Attach(Godot.SubViewport vp)
        {
            viewport = vp;
            native = null;
            foreach (var u in users) if (Godot.GodotObject.IsInstanceValid(u)) u.Texture = vp.GetTexture();
        }
        internal void Show(Godot.TextureRect tr)
        {
            if (!users.Contains(tr)) users.Add(tr);
            if (viewport != null && Godot.GodotObject.IsInstanceValid(viewport)) tr.Texture = viewport.GetTexture();
        }
        int w, h;
        public RenderTexture(int width, int height, int depth) { w = width; h = height; this.depth = depth; }
        public RenderTexture(int width, int height, int depth, RenderTextureFormat format) : this(width, height, depth) { this.format = format; }
        public RenderTexture(int width, int height, int depth, RenderTextureFormat format, int readWrite) : this(width, height, depth, format) { }
        public override int width { get => w; set => w = value; }
        public override int height { get => h; set => h = value; }
        public int depth { get; set; }
        public RenderTextureFormat format { get; set; }
        public bool enableRandomWrite { get; set; }
        public bool useMipMap { get; set; }
        public bool autoGenerateMips { get; set; } = true;
        public int antiAliasing { get; set; } = 1;
        public bool Create() => true;
        public bool IsCreated() => true;
        public void Release() { }
        public static RenderTexture active { get; set; }
        public static RenderTexture GetTemporary(int width, int height, int depthBuffer = 0, RenderTextureFormat format = RenderTextureFormat.Default) => new RenderTexture(width, height, depthBuffer, format);
        public static void ReleaseTemporary(RenderTexture temp) { }
    }

    public partial class Sprite : Object
    {
        internal Godot.Texture2D native; // The sprite's own picture: the whole texture or a region of a sheet.
        internal Godot.Texture2D sheet; // The whole texture when the sprite is a region of a sheet.
        internal Godot.Vector2 pivotFraction = new Godot.Vector2(0.5f, 0.5f); // Unity's pivot, origin bottom-left.
        float ppu = UnityConvert.PixelsPerUnit;
        public static Sprite Create(Texture2D texture, Rect rect, Vector2 pivot) => Create(texture, rect, pivot, UnityConvert.PixelsPerUnit);
        public static Sprite Create(Texture2D texture, Rect rect, Vector2 pivot, float pixelsPerUnit)
        {
            var whole = texture?.native;
            var s = new Sprite { name = texture?.name ?? "Sprite", native = whole, pixelsPerUnit = pixelsPerUnit };
            if (whole != null)
            {
                s.sheet = whole;
                s.native = new Godot.AtlasTexture { Atlas = whole, Region = new Godot.Rect2(rect.x, whole.GetHeight() - (rect.y + rect.height), rect.width, rect.height) };
            }
            s.pivotFraction = new Godot.Vector2(pivot.x, pivot.y);
            return s;
        }
        public Texture2D texture => new Texture2D { native = sheet ?? native, name = name };
        public float pixelsPerUnit { get => ppu; internal set => ppu = value; }
        public Vector2 pivot => new Vector2(pivotFraction.X * (native?.GetWidth() ?? 0), pivotFraction.Y * (native?.GetHeight() ?? 0));
        public Vector2 size => new Vector2((native?.GetWidth() ?? 0) / pixelsPerUnit, (native?.GetHeight() ?? 0) / pixelsPerUnit);
    }

    public partial class AudioClip : UnityEngine.Audio.AudioResource
    {
        internal Godot.AudioStream native;
        public float length => native != null ? (float)native.GetLength() : 0f;
    }

    public partial class Material : Object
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
            if (path.EndsWith(".inputactions", StringComparison.OrdinalIgnoreCase) && Godot.FileAccess.FileExists(path))
            {
                // An Input System action asset is JSON text; read it into a working asset.
                var asset = UnityEngine.InputSystem.InputActionAsset.FromJson(Godot.FileAccess.GetFileAsString(path));
                asset.name = name;
                if (t == typeof(UnityEngine.InputSystem.InputActionReference))
                {
                    var first = asset.FindAction(reference != null && reference.ContainsKey("name") ? (string)reference["name"] : "");
                    return new UnityEngine.InputSystem.InputActionReference { action = first };
                }
                return asset;
            }
            if (!Godot.ResourceLoader.Exists(path)) { Debug.LogWarning($"Asset {path} not found."); return null; }
            var res = Godot.ResourceLoader.Load(path);
            if (typeof(ScriptableObject).IsAssignableFrom(t) || (res.HasMeta("unity_asset") && path.EndsWith(".asset")))
                return LoadScriptable(res, t, name);
            if (t == typeof(Sprite)) return res is Godot.Texture2D st ? MakeSprite(st, name, reference) : null;
            if (typeof(Texture).IsAssignableFrom(t)) return res is Godot.Texture2D tt ? new Texture2D { native = tt, name = name } : null;
            if (t == typeof(AudioClip)) return res is Godot.AudioStream a ? new AudioClip { native = a, name = name } : null;
            if (t == typeof(Material)) return res is Godot.Material m ? new Material { native = m, name = name } : null;
            if (t == typeof(Mesh))
            {
                // A mesh of a model file: the model's meshes in order; the file id (4300000 + 2 * index) picks one.
                Godot.Mesh found = res as Godot.Mesh;
                if (found == null && res is Godot.PackedScene ps)
                {
                    var inst = ps.Instantiate();
                    var meshes = new List<Godot.MeshInstance3D>();
                    var stack = new Stack<Godot.Node>();
                    stack.Push(inst);
                    while (stack.Count > 0)
                    {
                        var n = stack.Pop();
                        if (n is Godot.MeshInstance3D mi && mi.Mesh != null) meshes.Add(mi);
                        var kids = n.GetChildren();
                        for (int i = kids.Count - 1; i >= 0; i--) stack.Push(kids[i]);
                    }
                    long fid = reference != null && reference.ContainsKey("id") ? (long)reference["id"] : 4300000;
                    int index = (int)((fid - 4300000) / 2);
                    if (index < 0 || index >= meshes.Count) index = 0;
                    if (meshes.Count > 0) found = (Godot.Mesh)meshes[index].Mesh.Duplicate(true);
                    inst.Free();
                }
                return found != null ? new Mesh { native = found, name = found.ResourceName } : null;
            }
            if (t == typeof(UnityEngine.Audio.AudioMixerGroup))
            {
                // A group of a mixer file: the group's bus is set on the converted audio sources already; the reference only needs to be non-null.
                return new UnityEngine.Audio.AudioMixerGroup { name = name };
            }
            if (t == typeof(UnityEngine.Audio.AudioMixer) || path.EndsWith(".mixer"))
            {
                // A Unity mixer: exposed parameters (SetFloat) reach the bus of the converted layout.
                var mixer = new UnityEngine.Audio.AudioMixer { name = name };
                if (res.HasMeta("exposed_parameters")) mixer.exposed = (Godot.Collections.Dictionary)res.GetMeta("exposed_parameters");
                return mixer;
            }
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
                // The rect is in pixels of the source image; Maximum Texture Size may have shrunk the imported texture.
                float sx = 1f, sy = 1f;
                if (data.ContainsKey("source_size"))
                {
                    var ss = (Godot.Collections.Array)data["source_size"];
                    int srcW = (int)(long)ss[0], srcH = (int)(long)ss[1];
                    if (srcW > 0 && srcH > 0 && (srcW > tex.GetWidth() || srcH > tex.GetHeight())) { sx = tex.GetWidth() / (float)srcW; sy = tex.GetHeight() / (float)srcH; }
                }
                x *= sx; y *= sy; w *= sx; h *= sy;
                var pv = (Godot.Collections.Array)data["pivot"];
                sprite.sheet = tex;
                sprite.native = new Godot.AtlasTexture { Atlas = tex, Region = new Godot.Rect2(x, tex.GetHeight() - (y + h), w, h) };
                sprite.pivotFraction = new Godot.Vector2((float)(double)pv[0], (float)(double)pv[1]);
                sprite.pixelsPerUnit = (float)(double)data["ppu"] * sx;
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
        // A sprite that is only a picture is a Sprite2D; one that an Animator plays is an AnimatedSprite2D.
        // A sliced or tiled sprite is a NinePatchRect.
        static bool IsSprite(Godot.Node n) => n is Godot.Sprite2D or Godot.AnimatedSprite2D or Godot.NinePatchRect;
        internal static Godot.CanvasItem Find(Godot.Node n) => IsSprite(n) ? (Godot.CanvasItem)n : (Godot.CanvasItem)n.GetChildren().OfType<Godot.Sprite2D>().FirstOrDefault()
            ?? (Godot.CanvasItem)n.GetChildren().OfType<Godot.AnimatedSprite2D>().FirstOrDefault() ?? n.GetChildren().OfType<Godot.NinePatchRect>().FirstOrDefault();
        Godot.CanvasItem Item => Find(gameObject.Node);
        Godot.Sprite2D Node => Item as Godot.Sprite2D;
        Godot.NinePatchRect Patch => Item as Godot.NinePatchRect;
        public bool enabled { get => Item?.Visible ?? false; set { if (Item != null) Item.Visible = value; } }
        public Sprite sprite
        {
            get
            {
                if (Item is Godot.AnimatedSprite2D a)
                {
                    var tex = a.SpriteFrames?.HasAnimation(a.Animation) == true ? a.SpriteFrames.GetFrameTexture(a.Animation, a.Frame) : null;
                    return tex != null ? new Sprite { native = tex, name = tex.ResourceName } : null;
                }
                if (Patch?.Texture != null) return new Sprite { native = Patch.Texture, name = Patch.Texture.ResourceName };
                return Node?.Texture != null ? new Sprite { native = Node.Texture, name = Node.Texture.ResourceName } : null;
            }
            set
            {
                if (Patch != null) { Patch.Texture = value?.native; return; }
                if (Node == null) return; // The frames of an animated sprite are the animation's business.
                Node.Texture = value?.native;
                if (value?.native != null)
                    Node.Offset = new Godot.Vector2((0.5f - value.pivotFraction.X) * value.native.GetWidth(), (value.pivotFraction.Y - 0.5f) * value.native.GetHeight());
            }
        }
        public Color color
        {
            get { var c = Item?.Modulate ?? Godot.Colors.White; return new Color(c.R, c.G, c.B, c.A); }
            set { if (Item != null) Item.Modulate = new Godot.Color(value.r, value.g, value.b, value.a); }
        }
        // Size of a sliced or tiled sprite in units; a plain sprite reports its texture size.
        public Vector2 size
        {
            get
            {
                if (Patch != null) return new Vector2(Patch.Size.X, Patch.Size.Y) / UnityConvert.PixelsPerUnit;
                var t = sprite?.native; return t == null ? Vector2.zero : new Vector2(t.GetWidth(), t.GetHeight()) / UnityConvert.PixelsPerUnit;
            }
            set { if (Patch != null) { Patch.Size = new Godot.Vector2(value.x, value.y) * UnityConvert.PixelsPerUnit; } }
        }
        public bool flipX
        {
            get => Item is Godot.AnimatedSprite2D a ? a.FlipH : Node?.FlipH ?? false;
            set { if (Item is Godot.AnimatedSprite2D a) a.FlipH = value; else if (Node != null) Node.FlipH = value; }
        }
        public bool flipY
        {
            get => Item is Godot.AnimatedSprite2D a ? a.FlipV : Node?.FlipV ?? false;
            set { if (Item is Godot.AnimatedSprite2D a) a.FlipV = value; else if (Node != null) Node.FlipV = value; }
        }
        public int sortingOrder
        {
            get => Item != null && Item.Get("order_in_layer").VariantType == Godot.Variant.Type.Int ? (int)Item.Get("order_in_layer") : 0;
            set { if (Item != null) Item.Set("order_in_layer", value); }
        }

        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(SpriteRenderer), go => Find(go.Node) != null ? new SpriteRenderer() : null);
    }

    // The Godot player (AudioStreamPlayer, 2D or 3D) on the object, or below it.
    public partial class AudioSource : Component
    {
        public AudioRolloffMode rolloffMode { get; set; } = AudioRolloffMode.Logarithmic;
        public float minDistance { get; set; } = 1f;
        public float maxDistance { get; set; } = 500f;
        public float spatialBlend { get; set; }
        public UnityEngine.Audio.AudioResource resource { get => clip; set => clip = value as AudioClip; }
        UnityEngine.Audio.AudioMixerGroup outputGroup;
        public UnityEngine.Audio.AudioMixerGroup outputAudioMixerGroup
        {
            get => outputGroup;
            set
            {
                outputGroup = value;
                if (Player != null && value != null && !string.IsNullOrEmpty(value.name)) Player.Set("bus", value.name);
            }
        }

        // The node of a destroyed object is gone: the source then answers with defaults instead of throwing.
        Godot.Node Player => gameObject == null || gameObject.Node == null || !Godot.GodotObject.IsInstanceValid(gameObject.Node) ? null
            : gameObject.Node is Godot.AudioStreamPlayer || gameObject.Node is Godot.AudioStreamPlayer2D || gameObject.Node is Godot.AudioStreamPlayer3D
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
            set { if (Player != null) Player.Call("seek", (double)value); }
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
            var p = new Godot.AudioStreamPlayer3D { Stream = c.native, VolumeDb = volume <= 0.0001f ? -80f : 20f * Mathf.Log10(volume), Position = UnityConvert.ToGodot(position) };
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
    public struct CreateSceneParameters { public LocalPhysicsMode localPhysicsMode; public CreateSceneParameters(LocalPhysicsMode mode) { localPhysicsMode = mode; } }

    public struct Scene
    {
        public string name { get; internal set; }
        public string path { get; internal set; }
        public int buildIndex { get; internal set; }
        public bool isLoaded { get; internal set; }
        internal Godot.Node root;
        public bool IsValid() => path != null;
        Godot.Node Root => root ?? UnityRuntime.Tree?.CurrentScene;
        public int rootCount => IsValid() ? Root?.GetChildCount() ?? 0 : 0;
        public GameObject[] GetRootGameObjects()
        {
            var list = new List<GameObject>();
            var cur = Root;
            if (cur != null && GameObject.IsGameObjectNode(cur)) list.Add(GameObject.FromNode(cur));
            if (cur != null) foreach (var ch in cur.GetChildren()) if (GameObject.IsGameObjectNode(ch)) list.Add(GameObject.FromNode(ch));
            return list.ToArray();
        }
        public bool Equals(Scene o) => path == o.path && name == o.name;
        public override bool Equals(object o) => o is Scene s && Equals(s);
        public override int GetHashCode() => (path ?? "").GetHashCode();
        public static bool operator ==(Scene a, Scene b) => a.Equals(b);
        public static bool operator !=(Scene a, Scene b) => !a.Equals(b);
    }
    public struct LoadSceneParameters
    {
        public LoadSceneMode loadSceneMode; public LocalPhysicsMode localPhysicsMode;
        public LoadSceneParameters(LoadSceneMode mode) { loadSceneMode = mode; localPhysicsMode = LocalPhysicsMode.None; }
        public LoadSceneParameters(LoadSceneMode mode, LocalPhysicsMode physics) { loadSceneMode = mode; localPhysicsMode = physics; }
    }

    public static class SceneManager
    {
        public static event Action<Scene, LoadSceneMode> sceneLoaded;
        public static event Action<Scene> sceneUnloaded;
        public static event Action<Scene, Scene> activeSceneChanged;
        internal static bool InBuild(string name) => Resolve(name) != null;
        internal static bool InBuild(int index) => index >= 0 && index < BuildScenes.Length;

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

        // A scene of the build that is not loaded is an invalid scene, like in Unity (scripts test IsValid() to decide to load it).
        static Scene DescribeLoaded(string path)
        {
            if (path != null && UnityRuntime.Tree != null)
                foreach (var r in LoadedRoots())
                    if (r.SceneFilePath == path) return DescribeRoot(r);
            return default;
        }

        static Scene Describe(string path)
        {
            var scene = new Scene
            {
                path = path, name = path == null ? "" : System.IO.Path.GetFileNameWithoutExtension(path),
                buildIndex = Array.IndexOf(BuildScenes, path), isLoaded = true,
            };
            if (path != null && UnityRuntime.Tree != null)
                foreach (var r in LoadedRoots()) if (r.SceneFilePath == path) { scene.root = r; break; }
            return scene;
        }

        // The scenes that are loaded: the main one first, then the additive ones.
        static List<Godot.Node> LoadedRoots()
        {
            var list = new List<Godot.Node>();
            var main = UnityRuntime.Tree?.CurrentScene;
            if (main != null) list.Add(main);
            UnityRuntime.AdditiveRoots.RemoveAll(r => !Godot.GodotObject.IsInstanceValid(r));
            foreach (var r in UnityRuntime.AdditiveRoots) if (r != main) list.Add(r);
            return list;
        }
        public static int sceneCount => Math.Max(1, LoadedRoots().Count);
        public static int loadedSceneCount => Math.Max(1, LoadedRoots().Count);
        public static Scene GetSceneAt(int index)
        {
            var roots = LoadedRoots();
            return index >= 0 && index < roots.Count ? DescribeRoot(roots[index]) : GetActiveScene();
        }
        static Scene DescribeRoot(Godot.Node root)
        {
            var s = Describe(root.SceneFilePath);
            s.root = root;
            return s;
        }
        // Unloads an additive scene (or the main scene when others remain; the next one becomes the main scene).
        static AsyncOperation Unload(string path)
        {
            var op = new AsyncOperation { isDone = true };
            var roots = LoadedRoots();
            Godot.Node hit = null;
            foreach (var r in roots) if (r.SceneFilePath == path) hit = r;
            if (hit == null) return op;
            var scene = DescribeRoot(hit);
            Scene? newActive = null;
            if (hit == UnityRuntime.Tree.CurrentScene)
            {
                if (roots.Count < 2) return op; // The last scene cannot be unloaded.
                var next = roots[1];
                UnityRuntime.AdditiveRoots.Remove(next);
                UnityRuntime.Tree.CurrentScene = next;
                newActive = DescribeRoot(next);
            }
            else UnityRuntime.AdditiveRoots.Remove(hit);
            sceneUnloaded?.Invoke(scene);
            if (newActive.HasValue) activeSceneChanged?.Invoke(scene, newActive.Value);
            // The operation is done when the scene's objects are really gone (OnDestroy has run), not when the unload was requested.
            op.isDone = false;
            var node = hit;
            node.TreeExited += () => op.Complete();
            UnityRuntime.RescuePersistent(node);
            node.QueueFree();
            return op;
        }
        public static Scene GetSceneByPath(string path) => DescribeLoaded(Resolve(path) ?? path);
        public static bool SetActiveScene(Scene scene)
        {
            if (scene.root == null || !Godot.GodotObject.IsInstanceValid(scene.root) || UnityRuntime.Tree == null) return scene.root == null;
            var main = UnityRuntime.Tree.CurrentScene;
            if (scene.root == main) return true;
            if (!scene.root.IsInsideTree() || scene.root.GetParent() != UnityRuntime.Tree.Root) return false;
            var previous = main != null ? DescribeRoot(main) : default;
            UnityRuntime.AdditiveRoots.Remove(scene.root);
            if (main != null) UnityRuntime.AdditiveRoots.Insert(0, main);
            UnityRuntime.Tree.CurrentScene = scene.root;
            activeSceneChanged?.Invoke(previous, DescribeRoot(scene.root));
            return true;
        }
        public static Scene CreateScene(string sceneName, CreateSceneParameters parameters = default) => new Scene { name = sceneName, path = "", isLoaded = true, buildIndex = -1 };
        public static void MoveGameObjectToScene(GameObject go, Scene scene) { }
        public static AsyncOperation UnloadSceneAsync(string sceneName) => Unload(Resolve(sceneName));
        public static AsyncOperation UnloadSceneAsync(int sceneBuildIndex) => Unload(GetSceneByBuildIndex(sceneBuildIndex).path);
        public static AsyncOperation UnloadSceneAsync(Scene scene) => Unload(scene.path);
        public static AsyncOperation LoadSceneAsync(string name, LoadSceneParameters p) => LoadSceneAsync(name, p.loadSceneMode);
        public static Scene LoadScene(string name, LoadSceneParameters p) { LoadScene(name, p.loadSceneMode); return Describe(Resolve(name)); }
        public static Scene GetActiveScene() => Describe(UnityRuntime.Tree?.CurrentScene?.SceneFilePath);
        public static Scene GetSceneByName(string name) => DescribeLoaded(Resolve(name));
        public static Scene GetSceneByBuildIndex(int i) => DescribeLoaded(i >= 0 && i < BuildScenes.Length ? BuildScenes[i] : null);

        public static void LoadScene(string name, LoadSceneMode mode = LoadSceneMode.Single) => Load(Resolve(name), name, mode);
        public static void LoadScene(int buildIndex, LoadSceneMode mode = LoadSceneMode.Single) =>
            Load(buildIndex >= 0 && buildIndex < BuildScenes.Length ? BuildScenes[buildIndex] : null, "build index " + buildIndex, mode);
        public static AsyncOperation LoadSceneAsync(string name, LoadSceneMode mode = LoadSceneMode.Single) { var op = new AsyncOperation(); Load(Resolve(name), name, mode, op); return op; }
        public static AsyncOperation LoadSceneAsync(int buildIndex, LoadSceneMode mode = LoadSceneMode.Single) { var op = new AsyncOperation(); Load(buildIndex >= 0 && buildIndex < BuildScenes.Length ? BuildScenes[buildIndex] : null, "build index " + buildIndex, mode, op); return op; }

        static void Load(string path, string what, LoadSceneMode mode, AsyncOperation op = null)
        {
            if (path == null) { Debug.LogError($"Scene '{what}' couldn't be loaded because it has not been added to the build settings."); op?.Complete(); return; }
            var tree = UnityRuntime.Tree;
            if (tree == null) { op?.Complete(); return; }
            var old = tree.CurrentScene?.SceneFilePath;
            if (mode == LoadSceneMode.Single)
            {
                if (old != null) sceneUnloaded?.Invoke(Describe(old));
                Time.timeScale = 1f;
                Time.InternalLevelLoaded();
                UnityRuntime.RescuePersistent(tree.CurrentScene);
                foreach (var r in UnityRuntime.AdditiveRoots.ToArray())
                    if (Godot.GodotObject.IsInstanceValid(r)) { sceneUnloaded?.Invoke(DescribeRoot(r)); UnityRuntime.RescuePersistent(r); r.QueueFree(); }
                UnityRuntime.AdditiveRoots.Clear();
                tree.CallDeferred(Godot.SceneTree.MethodName.ChangeSceneToFile, path);
            }
            else
            {
                var packed = Godot.ResourceLoader.Load<Godot.PackedScene>(path);
                var inst = packed.Instantiate();
                UnityRuntime.AdditiveRoots.Add(inst);
                tree.Root.AddChild(inst); // Immediately, so SetActiveScene and Find work right after the load call.
            }
            var previousActive = tree.CurrentScene != null ? DescribeRoot(tree.CurrentScene) : default;
            tree.ProcessFrame += NotifyOnce(Describe(path), mode, op, previousActive);
        }

        static Action NotifyOnce(Scene scene, LoadSceneMode mode, AsyncOperation op, Scene previousActive)
        {
            int frames = 0;
            Action a = null;
            a = () =>
            {
                if (++frames < 2) return;
                UnityRuntime.Tree.ProcessFrame -= a;
                UnityScripts.FlushNow();
                sceneLoaded?.Invoke(scene, mode);
                if (mode == LoadSceneMode.Single) activeSceneChanged?.Invoke(previousActive, scene);
                op?.Complete();
            };
            return a;
        }
    }
}
