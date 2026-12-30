using System;
using System.Collections.Generic;
using System.Linq;

// Types and members that the compile errors of a real project named (reasons file): material and property block access
// by id, Animator.Play overloads, Tilemap helper types, text and font types, audio filters, TouchScreenKeyboard and the
// Input System's player, on-screen controls, touch screen, user pairing and rebinding. Behaviour with no Godot counterpart
// is stored and read back.
namespace UnityEngine
{
    public partial class Material
    {
        public void SetFloat(int id, float value) => SetFloat(Shader.IdToName(id), value);
        public void SetInt(int id, int value) => SetInt(Shader.IdToName(id), value);
        public void SetColor(int id, Color value) => SetColor(Shader.IdToName(id), value);
        public void SetTexture(int id, Texture value) => SetTexture(Shader.IdToName(id), value);
        public float GetFloat(int id) => GetFloat(Shader.IdToName(id));
        public Color GetColor(int id) => GetColor(Shader.IdToName(id));
        public bool HasProperty(int id) => HasProperty(Shader.IdToName(id));
        public bool HasFloat(string name) => HasProperty(name);
        public bool HasFloat(int id) => HasProperty(id);
        public bool HasColor(string name) => HasProperty(name);
        public bool HasColor(int id) => HasProperty(id);
        public bool HasTexture(string name) => HasProperty(name);
        public bool HasTexture(int id) => HasProperty(id);
        public bool HasVector(string name) => HasProperty(name);
        public bool HasVector(int id) => HasProperty(id);
        public void SetVector(string name, Vector4 value)
        {
            if (native is Godot.ShaderMaterial sm) sm.SetShaderParameter(name, new Godot.Vector4(value.x, value.y, value.z, value.w));
            else if (native is Godot.BaseMaterial3D) { }
        }
        public void SetVector(int id, Vector4 value) => SetVector(Shader.IdToName(id), value);
        public void SetMatrix(string name, Matrix4x4 value) { }
        public void SetMatrix(int id, Matrix4x4 value) { }
        public void SetFloatArray(string name, float[] values) { }
        public void SetFloatArray(int id, float[] values) { }
        public void SetVectorArray(string name, Vector4[] values) { }
        public void SetTextureOffset(string name, Vector2 value) { }
        public void SetTextureScale(string name, Vector2 value) { }
        public Vector2 GetTextureOffset(string name) => Vector2.zero;
        public Vector2 GetTextureScale(string name) => Vector2.one;
        public void SetOverrideTag(string tag, string value) { }
        public bool IsKeywordEnabled(string keyword) => false;
        public int passCount => 1;
        public Shader shader { get; set; } = new Shader { name = "Standard" };
    }

    public partial class Renderer
    {
        public int sortingLayerID { get; set; }
    }


    public partial class Object
    {
        public static T[] FindObjectsByType<T>() where T : Object => FindObjectsOfType<T>();
        public static T[] FindObjectsByType<T>(FindObjectsSortMode sortMode, FindObjectsInactive inactive) where T : Object => FindObjectsOfType<T>(inactive == FindObjectsInactive.Include);
        public static T[] FindObjectsOfType<T>(FindObjectsInactive inactive) where T : Object => FindObjectsOfType<T>(inactive == FindObjectsInactive.Include);
        public static T[] FindObjectsOfType<T>(FindObjectsInactive inactive, FindObjectsSortMode sortMode) where T : Object => FindObjectsOfType<T>(inactive == FindObjectsInactive.Include);
        public static T FindFirstObjectByType<T>(FindObjectsInactive inactive, FindObjectsSortMode sortMode) where T : Object => FindObjectOfType<T>(inactive == FindObjectsInactive.Include);
    }

    public partial class Animator
    {
        public void Play(string stateName, int layer) => PlayState(stateName, layer);
        public void Play(string stateName, int layer, float normalizedTime) => PlayState(stateName, layer);
        public void Play(int stateNameHash, int layer) { var n = NameOf(stateNameHash); if (n != null) PlayState(n, layer); }
        public void Play(int stateNameHash, int layer, float normalizedTime) { var n = NameOf(stateNameHash); if (n != null) PlayState(n, layer); }
        // Members of Unity's Animator that scripts call and that have nothing to do here (the tree runs by itself).
        public bool applyRootMotion { get; set; }
        public bool hasRootMotion => false;
        public bool isInitialized => Tree != null;
        public bool fireEvents { get; set; } = true;
        public bool keepAnimatorControllerStateOnDisable { get; set; }
        public void Rebind() { }
        public void Update(float deltaTime) => Tree?.Advance(deltaTime);
        public void StartPlayback() { }
        public void StopPlayback() { }
        public bool HasState(int layerIndex, int stateID) { var n = NameOf(stateID); return n != null && (LayerOfState(GodotStateName(n)) >= 0); }
    }

    public partial class Component
    {
        public void GetComponents(Type type, List<Component> results) { results.Clear(); results.AddRange(gameObject.GetComponents(type)); }
    }

    public partial class GameObject
    {
        public void GetComponents(Type type, List<Component> results) { results.Clear(); results.AddRange(GetComponents(type)); }
    }

    public partial class Collider2D
    {
        bool? triggerOverride;
        public bool isTrigger { get => triggerOverride ?? gameObject.node is Godot.Area2D; set => triggerOverride = value; }
    }

    public class CapsuleCollider2D : Collider2D
    {
        public Vector2 size { get; set; } = Vector2.one;
        public CapsuleDirection2D direction { get; set; }
    }
    public enum CapsuleDirection2D { Vertical, Horizontal }
    public class EdgeCollider2D : Collider2D { public Vector2[] points { get; set; } = new Vector2[0]; public float edgeRadius { get; set; } }
    public class CompositeCollider2D : Collider2D { public int pathCount => 0; public int pointCount => 0; public GeometryType geometryType { get; set; } public enum GeometryType { Outlines, Polygons } public void GenerateGeometry() { } }


    // ---- Fonts, text, keyboards ----

    public class Font : Object
    {
        public Font() { }
        public Font(string fontName) { name = fontName; }
        public static Font CreateDynamicFontFromOSFont(string fontname, int size) => new Font(fontname);
        public static Font CreateDynamicFontFromOSFont(string[] fontnames, int size) => new Font(fontnames != null && fontnames.Length > 0 ? fontnames[0] : "");
        public static string[] GetOSInstalledFontNames() => new string[0];
        public int fontSize => 16;
        public bool dynamic => true;
        public int lineHeight => 20;
        public Material material { get; set; }
        public bool HasCharacter(char c) => true;
        public bool GetCharacterInfo(char ch, out CharacterInfo info, int size = 0, FontStyle style = FontStyle.Normal) { info = default; return true; }
        public static event Action<Font> textureRebuilt;
    }

    public struct CharacterInfo { public int index, size; public FontStyle style; public float advance; public int glyphWidth, glyphHeight, bearing, minY, maxY, minX, maxX; public Rect uvBottomLeftUnFlipped; }

    public enum TouchScreenKeyboardType { Default = 0, ASCIICapable = 1, NumbersAndPunctuation = 2, URL = 3, NumberPad = 4, PhonePad = 5, NamePhonePad = 6, EmailAddress = 7, NintendoNetworkAccount = 8, Social = 9, Search = 10 }

    public class TouchScreenKeyboard
    {
        public enum Status { Visible, Done, Canceled, LostFocus }
        public static bool isSupported => false;
        public static bool visible => false;
        public static bool isInPlaceEditingAllowed => true;
        public static Rect area => new Rect(0, 0, 0, 0);
        public static bool hideInput { get; set; }
        public string text { get; set; } = "";
        public bool active { get; set; }
        public bool canGetSelection => false;
        public bool canSetSelection => false;
        public Status status => Status.Done;
        public bool didCancel => false;
        public int characterLimit { get; set; }
        public static TouchScreenKeyboard Open(string text, TouchScreenKeyboardType keyboardType = TouchScreenKeyboardType.Default, bool autocorrection = true, bool multiline = false, bool secure = false, bool alert = false, string textPlaceholder = "", int characterLimit = 0)
            => new TouchScreenKeyboard { text = text ?? "", characterLimit = characterLimit };
        public void SetSelection(int start, int length) { }
    }

    public enum ThreadPriority { Low = 0, BelowNormal = 1, Normal = 2, High = 4 }

    // Unity 6's replacement for the instance id of an object.
    public struct EntityId : IEquatable<EntityId>, IComparable<EntityId>
    {
        readonly int value;
        public EntityId(int v) { value = v; }
        public static EntityId None => default;
        public static implicit operator int(EntityId id) => id.value;
        public static implicit operator EntityId(int id) => new EntityId(id);
        public bool Equals(EntityId other) => value == other.value;
        public override bool Equals(object obj) => obj is EntityId e && Equals(e);
        public override int GetHashCode() => value;
        public int CompareTo(EntityId other) => value.CompareTo(other.value);
        public static bool operator ==(EntityId a, EntityId b) => a.value == b.value;
        public static bool operator !=(EntityId a, EntityId b) => a.value != b.value;
        public override string ToString() => value.ToString();
    }

    public enum ParticleSystemStopAction { None, Disable, Destroy, Callback }
    public enum ParticleSystemScalingMode { Hierarchy, Local, Shape }
    public enum ParticleSystemSimulationSpace { Local, World, Custom }

    public partial class ParticleSystem
    {
        public ParticleSystemStopAction stopActionValue { get; set; }
    }

    // ---- Audio filters and zones: stored settings ----

    public class AudioLowPassFilter : Behaviour { public float cutoffFrequency { get; set; } = 5000f; public float lowpassResonanceQ { get; set; } = 1f; public AnimationCurve customCutoffCurve { get; set; } }
    public class AudioHighPassFilter : Behaviour { public float cutoffFrequency { get; set; } = 5000f; public float highpassResonanceQ { get; set; } = 1f; }
    public class AudioEchoFilter : Behaviour { public float delay { get; set; } = 500f; public float decayRatio { get; set; } = 0.5f; public float dryMix { get; set; } = 1f; public float wetMix { get; set; } = 1f; }
    public class AudioDistortionFilter : Behaviour { public float distortionLevel { get; set; } = 0.5f; }
    public class AudioChorusFilter : Behaviour { public float dryMix { get; set; } = 0.5f; public float wetMix1 { get; set; } = 0.5f; public float wetMix2 { get; set; } = 0.5f; public float wetMix3 { get; set; } = 0.5f; public float delay { get; set; } = 40f; public float rate { get; set; } = 0.8f; public float depth { get; set; } = 0.03f; }
    public class AudioReverbFilter : Behaviour { public AudioReverbPreset reverbPreset { get; set; } = AudioReverbPreset.Generic; public float dryLevel { get; set; } public float room { get; set; } public float roomHF { get; set; } public float decayTime { get; set; } = 1f; public float reverbLevel { get; set; } }
    public class AudioReverbZone : Behaviour { public float minDistance { get; set; } = 10f; public float maxDistance { get; set; } = 15f; public AudioReverbPreset reverbPreset { get; set; } = AudioReverbPreset.Generic; }
    public enum AudioReverbPreset { Off, Generic, PaddedCell, Room, Bathroom, LivingRoom, Stoneroom, Auditorium, Concerthall, Cave, Arena, Hangar, CarpettedHallway, Hallway, StoneCorridor, Alley, Forest, City, Mountains, Quarry, Plain, ParkingLot, SewerPipe, Underwater, Drugged, Dizzy, Psychotic, User }

}

namespace UnityEngine.EventSystems
{
    public struct RaycastResult
    {
        public GameObject gameObject { get; set; }
        public float distance { get; set; }
        public float index { get; set; }
        public int depth { get; set; }
        public int sortingLayer { get; set; }
        public int sortingOrder { get; set; }
        public Vector3 worldPosition { get; set; }
        public Vector3 worldNormal { get; set; }
        public Vector2 screenPosition { get; set; }
        public int displayIndex { get; set; }
        public bool isValid => gameObject != null;
        public void Clear() { this = default; }
        public override string ToString() => gameObject == null ? "Null" : gameObject.name;
    }
}

namespace UnityEngine.Tilemaps
{
    public enum TileFlags { None = 0, LockColor = 1, LockTransform = 2, InstantiateGameObjectRuntimeOnly = 4, LockAll = 3 }
    public enum SpriteMaskInteraction { None, VisibleInsideMask, VisibleOutsideMask }

    public struct TileData
    {
        public Sprite sprite;
        public Color color;
        public Matrix4x4 transform;
        public GameObject gameObject;
        public TileFlags flags;
        public Tile.ColliderType colliderType;
    }

    public struct TileAnimationData { public Sprite[] animatedSprites; public float animationSpeed; public float animationStartTime; }

    // What a custom tile sees of the map while it refreshes.
    public interface ITilemap
    {
        Vector3Int origin { get; }
        Vector3Int size { get; }
        BoundsInt cellBounds { get; }
        Sprite GetSprite(Vector3Int position);
        Color GetColor(Vector3Int position);
        Matrix4x4 GetTransformMatrix(Vector3Int position);
        TileFlags GetTileFlags(Vector3Int position);
        TileBase GetTile(Vector3Int position);
        T GetTile<T>(Vector3Int position) where T : TileBase;
        void RefreshTile(Vector3Int position);
    }

    public enum TilemapRendererSortOrder { BottomLeft, BottomRight, TopLeft, TopRight }
    public enum TilemapRendererMode { Chunk, Individual }

    public class TilemapRenderer : Renderer
    {
        public TilemapRendererSortOrder sortOrder { get; set; }
        public TilemapRendererMode mode { get; set; }
        public int maxTileFlushCount { get; set; } = 500;
        public int maxChunkCount { get; set; } = 16;
        public Vector3Int chunkSize { get; set; } = new Vector3Int(32, 32, 32);
        public SpriteMaskInteraction maskInteraction { get; set; }
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(TilemapRenderer), go => go.Node is Godot.TileMapLayer ? new TilemapRenderer() : null);
    }

    public class TilemapCollider2D : Collider2D
    {
        public uint extrusionFactor { get; set; }
        // The collision of the tile layer as a whole (switched off by the import when the collider is disabled in Unity).
        public override bool enabled
        {
            get => go_layer != null && go_layer.CollisionEnabled;
            set { if (go_layer != null) go_layer.CollisionEnabled = value; }
        }
        Godot.TileMapLayer go_layer
        {
            get
            {
                if (gameObject.Node is Godot.TileMapLayer self) return self;
                foreach (var c in gameObject.Node.GetChildren()) if (c is Godot.TileMapLayer l) return l;
                return null;
            }
        }
        public float maximumTileChangeCount { get; set; } = 1000f;
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(TilemapCollider2D), go => go.Node is Godot.TileMapLayer ? new TilemapCollider2D() : null);
    }
}

namespace TMPro
{
    public struct TMP_CharacterInfo
    {
        public char character; public int index; public int lineNumber; public int wordNumber; public bool isVisible; public int vertexIndex;
    }
    public struct TMP_LineInfo { public int characterCount; public int firstCharacterIndex; public int lastCharacterIndex; public int wordCount; }
    public struct TMP_WordInfo { public int firstCharacterIndex; public int lastCharacterIndex; public int characterCount; }
    // What typewriter effects read of a laid out text: the number of characters, lines and words (computed from the plain text).
    public class TMP_TextInfo
    {
        public int characterCount, lineCount, wordCount, pageCount = 1, spaceCount, materialCount = 1;
        public TMP_CharacterInfo[] characterInfo;
        public TMP_LineInfo[] lineInfo;
        public TMP_WordInfo[] wordInfo;
        public TMP_TextInfo() { characterInfo = new TMP_CharacterInfo[0]; lineInfo = new TMP_LineInfo[0]; wordInfo = new TMP_WordInfo[0]; }
        public TMP_TextInfo(string plain)
        {
            plain = plain ?? "";
            characterCount = plain.Length;
            lineCount = plain.Length == 0 ? 0 : plain.Split('\n').Length;
            characterInfo = new TMP_CharacterInfo[plain.Length];
            int line = 0, word = 0; bool inWord = false;
            for (int i = 0; i < plain.Length; i++)
            {
                char c = plain[i];
                bool ws = char.IsWhiteSpace(c);
                if (ws) spaceCount++;
                if (!ws && !inWord) { word++; inWord = true; } else if (ws) inWord = false;
                characterInfo[i] = new TMP_CharacterInfo { character = c, index = i, lineNumber = line, wordNumber = word, isVisible = !ws };
                if (c == '\n') line++;
            }
            wordCount = word;
            lineInfo = new TMP_LineInfo[lineCount];
            wordInfo = new TMP_WordInfo[wordCount];
        }
        public void Clear() { characterCount = lineCount = wordCount = 0; }
    }
    public enum TextWrappingModes { NoWrap, Normal, PreserveWhitespace, PreserveWhitespaceNoWrap }
    public enum TextOverflowModes { Overflow, Ellipsis, Masking, Truncate, ScrollRect, Page, Linked }
    public class TMP_FontAsset : UnityEngine.ScriptableObject
    {
        public static TMP_FontAsset CreateFontAsset(UnityEngine.Font font) => new TMP_FontAsset { name = font?.name ?? "" };
        public UnityEngine.Font sourceFontFile { get; set; }
        public System.Collections.Generic.List<TMP_FontAsset> fallbackFontAssetTable { get; set; } = new System.Collections.Generic.List<TMP_FontAsset>();
    }
}
