using System;
using System.Collections.Generic;
using System.Linq;

// Members and overloads that Unity scripts use on components the compat layer already has, found by the reasons file of
// an import (missing symbol, direct lines). Behaviour that has no Godot counterpart is stored and read back.
namespace UnityEngine
{
    public partial class Component
    {
        public void SendMessage(string methodName, SendMessageOptions options) => gameObject.SendMessage(methodName, null, options);
        public void SendMessageUpwards(string methodName, SendMessageOptions options) => gameObject.SendMessageUpwards(methodName, null, options);
        public void SendMessageUpwards(string methodName, object value, SendMessageOptions options) => gameObject.SendMessageUpwards(methodName, value, options);
        public void BroadcastMessage(string methodName, SendMessageOptions options) => gameObject.BroadcastMessage(methodName, null, options);
        public void BroadcastMessage(string methodName, object value, SendMessageOptions options) => gameObject.BroadcastMessage(methodName, value, options);
        public void GetComponentsInChildren<T>(List<T> results) where T : class => gameObject.GetComponentsInChildren(results);
        public void GetComponentsInChildren<T>(bool includeInactive, List<T> results) where T : class => gameObject.GetComponentsInChildren(includeInactive, results);
        public void GetComponentsInParent<T>(bool includeInactive, List<T> results) where T : class { results.Clear(); results.AddRange(gameObject.GetComponentsInParent<T>(includeInactive)); }
        public Component[] GetComponents(Type type) => gameObject.GetComponents(type);
    }

    public partial class GameObject
    {
        public GameObject() : this("GameObject") { }
        public GameObject(string name, params Type[] components) : this(name) { foreach (var t in components) AddComponent(t); }
        // Unity code reaches the object through a component or the object itself.
        public GameObject gameObject => this;

        public Component AddComponent(Type type)
        {
            if (type == null || !typeof(Component).IsAssignableFrom(type)) return null;
            var existing = GetComponentOfType(type) as Component;
            if (existing != null && !typeof(MonoBehaviour).IsAssignableFrom(type)) return existing; // A built-in view over the node.
            var c = (Component)Activator.CreateInstance(type, true);
            c.Attach(this);
            components.Add(c);
            if (c is MonoBehaviour mb) UnityRuntime.RegisterBehaviour(mb);
            return c;
        }
    }

    public partial class Object
    {
        public static Object[] FindObjectsByType(Type type, FindObjectsSortMode sortMode) => FindObjectsOfType(type);
        public static Object[] FindObjectsByType(Type type, FindObjectsInactive inactive, FindObjectsSortMode sortMode) => FindObjectsOfType(type, inactive == FindObjectsInactive.Include);
        public static Object FindFirstObjectByType(Type type) => FindObjectOfType(type);
        public static Object FindAnyObjectByType(Type type) => FindObjectOfType(type);
    }

    public partial class Renderer
    {
        public void SetPropertyBlock(MaterialPropertyBlock block, int materialIndex) => SetPropertyBlock(block);
        public void GetPropertyBlock(MaterialPropertyBlock block, int materialIndex) => GetPropertyBlock(block);
    }

    public partial class SkinnedMeshRenderer
    {
        Godot.MeshInstance3D Instance => gameObject.node as Godot.MeshInstance3D ?? gameObject.node.GetChildren().OfType<Godot.MeshInstance3D>().FirstOrDefault();
        public Mesh sharedMesh
        {
            get => Instance?.Mesh == null ? null : new Mesh { native = Instance.Mesh, name = Instance.Mesh.ResourceName };
            set { if (Instance != null) Instance.Mesh = value?.native; }
        }
        public Mesh mesh => sharedMesh;
        public Transform rootBone { get; set; }
        public Transform[] bones { get; set; } = new Transform[0];
        public int quality { get; set; }
    }

    public partial class Material
    {
        public Material() { native = new Godot.StandardMaterial3D(); }
        public Material(Shader shader) { native = new Godot.StandardMaterial3D(); name = shader?.name ?? "Material"; }
        public Material(Material source) { native = source?.native?.Duplicate() as Godot.Material ?? new Godot.StandardMaterial3D(); name = source?.name ?? "Material"; }
        public Material(string shaderSource) { native = new Godot.StandardMaterial3D(); }
        readonly Dictionary<string, Vector4> vectors = new Dictionary<string, Vector4>();
        public Vector4 GetVector(string name)
        {
            if (native is Godot.ShaderMaterial sm && sm.GetShaderParameter(name).VariantType == Godot.Variant.Type.Vector4)
            { var v = sm.GetShaderParameter(name).AsVector4(); return new Vector4(v.X, v.Y, v.Z, v.W); }
            return vectors.TryGetValue(name, out var s) ? s : Vector4.zero;
        }
        public Vector4 GetVector(int id) => GetVector(Shader.IdToName(id));
    }

    public partial class AudioClip
    {
        public int frequency => 44100;
        public int channels => 2;
        public int samples => (int)(length * frequency);
    }

    public partial class Rigidbody2D
    {
        public Vector2 linearVelocity { get => velocity; set => velocity = value; }
        public float linearDamping { get => drag; set => drag = value; }
        public float angularDamping { get => angularDrag; set => angularDrag = value; }
    }

    public partial class Collider2D
    {
        internal Godot.CollisionShape2D ShapeNode
        {
            get
            {
                foreach (var c in gameObject.node.GetChildren()) if (c is Godot.CollisionShape2D s) return s;
                return null;
            }
        }
        // Local offset of the shape from the object, in units.
        public Vector2 offset
        {
            get => ShapeNode == null ? Vector2.zero : UnityConvert.ToUnity2(ShapeNode.Position);
            set { if (ShapeNode != null) ShapeNode.Position = UnityConvert.ToGodot2(value); }
        }
        // World-space box around the shape (Unity units, y up). An object with several shapes, polygons or a tile layer (a composite)
        // gives the box around all of them.
        public Bounds bounds
        {
            get
            {
                float minX = float.MaxValue, minY = float.MaxValue, maxX = float.MinValue, maxY = float.MinValue;
                void Add(Godot.Transform2D xf, Godot.Vector2 p)
                {
                    var w = UnityConvert.ToUnity2(xf * p);
                    minX = Mathf.Min(minX, w.x); maxX = Mathf.Max(maxX, w.x); minY = Mathf.Min(minY, w.y); maxY = Mathf.Max(maxY, w.y);
                }
                foreach (var c in gameObject.node.GetChildren())
                {
                    if (c is Godot.CollisionShape2D cs && cs.Shape != null)
                    {
                        var rect = cs.Shape.GetRect();
                        var xf = cs.GlobalTransform;
                        Add(xf, rect.Position); Add(xf, rect.Position + new Godot.Vector2(rect.Size.X, 0)); Add(xf, rect.Position + new Godot.Vector2(0, rect.Size.Y)); Add(xf, rect.End);
                    }
                    else if (c is Godot.CollisionPolygon2D cp)
                    {
                        var xf = cp.GlobalTransform;
                        foreach (var p in cp.Polygon) Add(xf, p);
                    }
                    else if (this is CompositeCollider2D && c is Godot.TileMapLayer tl && tl.TileSet != null)
                    {
                        var used = tl.GetUsedRect();
                        var ts = tl.TileSet.TileSize;
                        var xf = tl.GlobalTransform;
                        var a = new Godot.Vector2(used.Position.X * ts.X, used.Position.Y * ts.Y);
                        var b = new Godot.Vector2(used.End.X * ts.X, used.End.Y * ts.Y);
                        Add(xf, a); Add(xf, b); Add(xf, new Godot.Vector2(a.X, b.Y)); Add(xf, new Godot.Vector2(b.X, a.Y));
                    }
                }
                if (minX > maxX) return new Bounds(gameObject.transform.position, Vector3.zero);
                return new Bounds(new Vector3((minX + maxX) * 0.5f, (minY + maxY) * 0.5f, gameObject.transform.position.z), new Vector3(maxX - minX, maxY - minY, 0f));
            }
        }
        public float density { get; set; } = 1f;
        public bool usedByComposite { get; set; }
    }

    public partial class BoxCollider2D
    {
        public Vector2 size
        {
            get => ShapeNode?.Shape is Godot.RectangleShape2D r ? new Vector2(r.Size.X, r.Size.Y) / UnityConvert.PixelsPerUnit : Vector2.zero;
            set { if (ShapeNode?.Shape is Godot.RectangleShape2D r) r.Size = new Godot.Vector2(value.x, value.y) * UnityConvert.PixelsPerUnit; }
        }
    }

    public partial class CircleCollider2D
    {
        public float radius
        {
            get => ShapeNode?.Shape is Godot.CircleShape2D c ? c.Radius / UnityConvert.PixelsPerUnit : 0f;
            set { if (ShapeNode?.Shape is Godot.CircleShape2D c) c.Radius = value * UnityConvert.PixelsPerUnit; }
        }
    }

    public partial class Canvas
    {
        public Camera worldCamera { get; set; }
        public int planeDistance { get; set; } = 100;
        public bool overrideSorting { get; set; }
        public string sortingLayerName { get; set; } = "Default";
        public bool pixelPerfect { get; set; }
        // Layout runs when Godot sorts its containers; nothing to force here.
        public static void ForceUpdateCanvases() { }
    }

    public partial class RectTransform
    {
        public Vector3 anchoredPosition3D
        {
            get { var p = anchoredPosition; return new Vector3(p.x, p.y, 0f); }
            set => anchoredPosition = new Vector2(value.x, value.y);
        }
    }

    public partial class Transform
    {
        public Matrix4x4 localToWorldMatrix => Matrix4x4.TRS(position, rotation, lossyScale);
        public Matrix4x4 worldToLocalMatrix => localToWorldMatrix.inverse;
    }

    public partial class LineRenderer
    {
        Gradient gradient = new Gradient();
        AnimationCurve curve = AnimationCurve.Linear(0f, 1f, 1f, 1f);
        public Gradient colorGradient { get => gradient; set { gradient = value ?? new Gradient(); startColor = gradient.Evaluate(0f); endColor = gradient.Evaluate(1f); } }
        public AnimationCurve widthCurve { get => curve; set { curve = value ?? AnimationCurve.Linear(0f, 1f, 1f, 1f); startWidth = curve.Evaluate(0f); endWidth = curve.Evaluate(1f); } }
    }

    public partial class ParticleSystem
    {
        // The Godot particle nodes run in real time; a simulation step starts the system and is otherwise ignored.
        public void Simulate(float t) => Simulate(t, true, true, true);
        public void Simulate(float t, bool withChildren) => Simulate(t, withChildren, true, true);
        public void Simulate(float t, bool withChildren, bool restart) => Simulate(t, withChildren, restart, true);
        public void Simulate(float t, bool withChildren, bool restart, bool fixedTimeStep) { if (restart) Play(withChildren); }
    }

    public partial class AudioSource
    {
        public float panStereo { get; set; }
        public bool bypassReverbZones { get; set; }
        public bool bypassEffects { get; set; }
        public bool bypassListenerEffects { get; set; }
        readonly Dictionary<AudioSourceCurveType, AnimationCurve> customCurves = new Dictionary<AudioSourceCurveType, AnimationCurve>();
        public void SetCustomCurve(AudioSourceCurveType type, AnimationCurve curve) { customCurves[type] = curve; }
        public AnimationCurve GetCustomCurve(AudioSourceCurveType type) => customCurves.TryGetValue(type, out var c) ? c : null;
        public void Play(ulong delay) => Play();
        public void PlayDelayed(float delay) => Play();
        public void PlayScheduled(double time) => Play();
        public void SetScheduledStartTime(double time) { }
        public void SetScheduledEndTime(double time) { }
        public bool isActiveAndEnabled => gameObject != null && gameObject.activeInHierarchy && enabled;
        bool sourceEnabled = true;
        public bool enabled { get => sourceEnabled; set { sourceEnabled = value; if (!value) Stop(); } }
        public int timeSamples
        {
            get => (int)(time * (clip?.frequency ?? 44100));
            set => time = value / (float)(clip?.frequency ?? 44100);
        }
        public void GetSpectrumData(float[] samples, int channel, FFTWindow window) => AudioListener.GetSpectrumData(samples, channel, window);
        public float[] GetSpectrumData(int numSamples, int channel, FFTWindow window) { var a = new float[numSamples]; GetSpectrumData(a, channel, window); return a; }
        public void GetOutputData(float[] samples, int channel) => AudioListener.GetOutputData(samples, channel);
    }

    public partial class Animator
    {
        public bool isActiveAndEnabled => gameObject != null && gameObject.activeInHierarchy;
        public AnimatorUpdateMode updateMode { get; set; }
        // Fading is not modelled: a cross fade starts the state (on its layer) right away.
        public void CrossFade(string stateName, float normalizedTransitionDuration) => PlayState(stateName, -1);
        public void CrossFade(string stateName, float normalizedTransitionDuration, int layer) => PlayState(stateName, layer);
        public void CrossFade(string stateName, float normalizedTransitionDuration, int layer, float normalizedTimeOffset) => PlayState(stateName, layer);
        public void CrossFade(string stateName, float normalizedTransitionDuration, int layer, float normalizedTimeOffset, float normalizedTransitionTime) => PlayState(stateName, layer);
        public void Play(int stateNameHash) { var n = NameOf(stateNameHash); if (n != null) PlayState(n, -1); }
        public void CrossFade(int stateHashName, float normalizedTransitionDuration) => Play(stateHashName);
        public void CrossFade(int stateHashName, float normalizedTransitionDuration, int layer) => Play(stateHashName, layer);
        public void CrossFade(int stateHashName, float normalizedTransitionDuration, int layer, float normalizedTimeOffset) => Play(stateHashName, layer);
        public void CrossFadeInFixedTime(string stateName, float fixedTransitionDuration) => PlayState(stateName, -1);
        public void CrossFadeInFixedTime(string stateName, float fixedTransitionDuration, int layer) => PlayState(stateName, layer);
        public void CrossFadeInFixedTime(string stateName, float fixedTransitionDuration, int layer, float fixedTimeOffset) => PlayState(stateName, layer);
        public void CrossFadeInFixedTime(int stateHashName, float fixedTransitionDuration) => Play(stateHashName);
        public void CrossFadeInFixedTime(int stateHashName, float fixedTransitionDuration, int layer) => Play(stateHashName, layer);
        public void CrossFadeInFixedTime(int stateHashName, float fixedTransitionDuration, int layer, float fixedTimeOffset) => Play(stateHashName, layer);
        // The bone of an imported humanoid, found by name below the animator's object.
        public Transform GetBoneTransform(HumanBodyBones bone)
        {
            var found = gameObject.node.FindChild("*" + bone + "*", true, false) ?? gameObject.node.FindChild("*" + bone.ToString().Replace("Left", "").Replace("Right", "") + "*", true, false);
            return found == null ? null : GameObject.OwnerOf(found)?.transform;
        }
    }
}

namespace UnityEngine
{
    public partial class Shader
    {
        // Shader.IdToName / PropertyToID registry lives in ApiBatch.cs
    }
}

namespace UnityEngine
{
    [Flags]
    public enum EventModifiers { None = 0, Shift = 1, Control = 2, Alt = 4, Command = 8, Numeric = 16, CapsLock = 32, FunctionKey = 64 }

    public enum ScaleMode { StretchToFill, ScaleAndCrop, ScaleToFit }
}
