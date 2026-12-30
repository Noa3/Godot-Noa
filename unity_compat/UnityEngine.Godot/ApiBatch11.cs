// Types that scripts declare fields and locals with. Members follow the public Unity documentation; state only where the
// engine has no counterpart (a call warns once through UnityStub only where it would change what the player sees).
// Nothing is copied from Unity.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    // ---- Renderers ----

    public enum ParticleSystemRenderMode { Billboard, Stretch, HorizontalBillboard, VerticalBillboard, Mesh, None }
    public enum ParticleSystemSortMode { None, Distance, OldestInFront, YoungestInFront, Depth }

    public class ParticleSystemRenderer : Renderer
    {
        public ParticleSystemRenderMode renderMode { get; set; } = ParticleSystemRenderMode.Billboard;
        public ParticleSystemSortMode sortMode { get; set; } = ParticleSystemSortMode.None;
        public float sortingFudge { get; set; }
        public float minParticleSize { get; set; }
        public float maxParticleSize { get; set; } = 0.5f;
        public float velocityScale { get; set; }
        public float lengthScale { get; set; } = 2f;
        public float cameraVelocityScale { get; set; }
        public float normalDirection { get; set; } = 1f;
        public Mesh mesh { get; set; }
        public Material trailMaterial { get; set; }
        public int meshCount => mesh != null ? 1 : 0;
        public bool alignment3D => false;

        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(ParticleSystemRenderer), go =>
            go.GetComponent<ParticleSystem>() != null ? new ParticleSystemRenderer() : null);
    }

    public class TrailRenderer : Renderer
    {
        public float time { get; set; } = 5f;
        public float startWidth { get; set; } = 1f;
        public float endWidth { get; set; }
        public float widthMultiplier { get; set; } = 1f;
        public Color startColor { get; set; } = Color.white;
        public Color endColor { get; set; } = Color.white;
        public Gradient colorGradient { get; set; } = new Gradient();
        public AnimationCurve widthCurve { get; set; } = new AnimationCurve();
        public bool emitting { get; set; } = true;
        public bool autodestruct { get; set; }
        public bool alignment3D => false;
        public int numCornerVertices { get; set; }
        public int numCapVertices { get; set; }
        public float minVertexDistance { get; set; } = 0.1f;
        public int positionCount => 0;
        public bool generateLightingData { get; set; }
        public void Clear() { }
        public void AddPosition(Vector3 position) { }
        public Vector3 GetPosition(int index) => Vector3.zero;
        public void SetPosition(int index, Vector3 position) { }
        public void SetPositions(Vector3[] positions) { }
    }

    // ---- 2D collider ----

    public class PolygonCollider2D : Collider2D
    {
        readonly List<Vector2[]> paths = new List<Vector2[]>();
        Godot.CollisionPolygon2D Poly => gameObject.node.GetChildren().OfType<Godot.CollisionPolygon2D>().FirstOrDefault();
        public int pathCount
        {
            get => Math.Max(paths.Count, Poly != null ? 1 : 0);
            set { while (paths.Count < value) paths.Add(new Vector2[0]); while (paths.Count > value) paths.RemoveAt(paths.Count - 1); }
        }
        public Vector2[] points
        {
            get => GetPath(0);
            set => SetPath(0, value);
        }
        public int GetTotalPointCount() { int n = 0; for (int i = 0; i < pathCount; i++) n += GetPath(i).Length; return n; }
        public Vector2[] GetPath(int index)
        {
            if (index < paths.Count) return paths[index];
            if (index == 0 && Poly != null) return Poly.Polygon.Select(UnityConvert.ToUnity2).ToArray();
            return new Vector2[0];
        }
        public void SetPath(int index, Vector2[] points)
        {
            while (paths.Count <= index) paths.Add(new Vector2[0]);
            paths[index] = points ?? new Vector2[0];
            if (index == 0 && Poly != null) Poly.Polygon = paths[0].Select(UnityConvert.ToGodot2).ToArray();
        }
        public void CreatePrimitive(int sides, Vector2? scale = null, Vector2? offset = null)
        {
            var s = scale ?? Vector2.one; var o = offset ?? Vector2.zero;
            var pts = new Vector2[Math.Max(3, sides)];
            for (int i = 0; i < pts.Length; i++)
            {
                float a = 2f * Mathf.PI * i / pts.Length;
                pts[i] = new Vector2(Mathf.Cos(a) * s.x * 0.5f, Mathf.Sin(a) * s.y * 0.5f) + o;
            }
            SetPath(0, pts);
        }

        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(PolygonCollider2D), go =>
            go.node.GetChildren().OfType<Godot.CollisionPolygon2D>().Any() || go.node is Godot.CollisionPolygon2D ? new PolygonCollider2D() : null);
    }

    // ---- Animation (legacy) and controllers ----

    [Serializable]
    public class AnimationEvent
    {
        public string functionName;
        public float time;
        public int intParameter;
        public float floatParameter;
        public string stringParameter;
        public Object objectReferenceParameter;
    }

    public class AnimationClip : Object
    {
        public float length { get; set; }
        public float frameRate { get; set; } = 60f;
        public WrapMode wrapMode { get; set; } = WrapMode.Default;
        public bool legacy { get; set; }
        public bool empty => true;
        public bool isLooping { get => wrapMode == WrapMode.Loop; set => wrapMode = value ? WrapMode.Loop : WrapMode.Default; }
        public AnimationEvent[] events { get; set; } = new AnimationEvent[0];
        public Bounds localBounds { get; set; }
        public void AddEvent(AnimationEvent evt) { events = events.Concat(new[] { evt }).ToArray(); }
        public void ClearCurves() { }
        public void SetCurve(string relativePath, Type type, string propertyName, AnimationCurve curve) { }
        public void EnsureQuaternionContinuity() { }
        public void SampleAnimation(GameObject go, float time) { }
    }

    public class RuntimeAnimatorController : Object
    {
        public virtual AnimationClip[] animationClips => new AnimationClip[0];
    }

    public struct AnimationClipPair { public AnimationClip originalClip; public AnimationClip overrideClip; }

    public class AnimatorOverrideController : RuntimeAnimatorController
    {
        readonly Dictionary<string, AnimationClip> overrides = new Dictionary<string, AnimationClip>();
        public AnimatorOverrideController() { }
        public AnimatorOverrideController(RuntimeAnimatorController controller) { runtimeAnimatorController = controller; }
        public RuntimeAnimatorController runtimeAnimatorController { get; set; }
        public AnimationClip this[string name]
        {
            get => overrides.TryGetValue(name, out var c) ? c : null;
            set => overrides[name] = value;
        }
        public AnimationClip this[AnimationClip clip]
        {
            get => clip != null && overrides.TryGetValue(clip.name, out var c) ? c : null;
            set { if (clip != null) overrides[clip.name] = value; }
        }
        public void GetOverrides(List<KeyValuePair<AnimationClip, AnimationClip>> overrideList)
        {
            overrideList.Clear();
            foreach (var kv in overrides) overrideList.Add(new KeyValuePair<AnimationClip, AnimationClip>(new AnimationClip { name = kv.Key }, kv.Value));
        }
        public void ApplyOverrides(IList<KeyValuePair<AnimationClip, AnimationClip>> overrideList)
        {
            foreach (var kv in overrideList) if (kv.Key != null) overrides[kv.Key.name] = kv.Value;
        }
        public override AnimationClip[] animationClips => runtimeAnimatorController?.animationClips ?? new AnimationClip[0];
    }

    public partial class Animator
    {
        RuntimeAnimatorController controller;
        // An Animator whose controller was imported has one (scripts test it for null before they use the Animator: Pixel Crushers' UIPanel
        // only sets its triggers when runtimeAnimatorController != null).
        public RuntimeAnimatorController runtimeAnimatorController
        {
            get
            {
                if (controller == null && Tree != null)
                {
                    controller = new ImportedAnimatorController(this);
                    if (UnityTrace.Animator) UnityTrace.Log($"[animator] runtimeAnimatorController of {UnityTrace.PathOf(this)} read: the imported controller (was null before)");
                }
                return controller;
            }
            set { controller = value; controllerSetByScript = true; }
        }

        sealed class ImportedAnimatorController : RuntimeAnimatorController
        {
            readonly Animator owner;
            public ImportedAnimatorController(Animator a) { owner = a; }
            public override AnimationClip[] animationClips
            {
                get
                {
                    var t = owner.Tree;
                    var player = t != null ? t.GetNodeOrNull<Godot.AnimationPlayer>(t.AnimPlayer) : null;
                    if (player == null) return new AnimationClip[0];
                    var list = new List<AnimationClip>();
                    foreach (string n in player.GetAnimationList()) list.Add(new AnimationClip { name = n });
                    return list.ToArray();
                }
            }
        }
    }

    public enum AnimatorUpdateMode { Normal, AnimatePhysics, UnscaledTime }
    public enum AnimatorCullingMode { AlwaysAnimate, CullUpdateTransforms, CullCompletely }

    public class AnimationState : TrackedReference
    {
        public bool enabled { get; set; } = true;
        public float weight { get; set; } = 1f;
        public WrapMode wrapMode { get; set; } = WrapMode.Default;
        public float time { get; set; }
        public float normalizedTime { get; set; }
        public float speed { get; set; } = 1f;
        public float normalizedSpeed { get; set; } = 1f;
        public float length => clip != null ? clip.length : 0f;
        public int layer { get; set; }
        public AnimationClip clip { get; internal set; }
        public string name { get; set; }
    }

    public class TrackedReference { }

    public enum PlayMode { StopSameLayer = 0, StopAll = 4 }
    public enum QueueMode { CompleteOthers = 0, PlayNow = 2 }

    // The legacy Animation component: it keeps clips and playing state; playback is the Animator's business.
    public class Animation : Behaviour, IEnumerable
    {
        readonly Dictionary<string, AnimationState> states = new Dictionary<string, AnimationState>();
        string playing;
        public AnimationClip clip { get; set; }
        public bool playAutomatically { get; set; } = true;
        public WrapMode wrapMode { get; set; } = WrapMode.Default;
        public bool animatePhysics { get; set; }
        public AnimatorCullingMode cullingType { get; set; }
        public bool isPlaying => playing != null;
        public AnimationState this[string name] => states.TryGetValue(name, out var s) ? s : null;
        public bool IsPlaying(string name) => playing == name;
        public bool Play() { playing = clip?.name ?? ""; return true; }
        public bool Play(string animation) { playing = animation; return true; }
        public bool Play(string animation, PlayMode mode) => Play(animation);
        public bool Play(PlayMode mode) => Play();
        public void CrossFade(string animation) => Play(animation);
        public void CrossFade(string animation, float fadeLength) => Play(animation);
        public void CrossFade(string animation, float fadeLength, PlayMode mode) => Play(animation);
        public AnimationState CrossFadeQueued(string animation) { Play(animation); return this[animation]; }
        public void Blend(string animation) { }
        public void Blend(string animation, float targetWeight) { }
        public void Blend(string animation, float targetWeight, float fadeLength) { }
        public AnimationState PlayQueued(string animation) { Play(animation); return this[animation]; }
        public void Stop() { playing = null; }
        public void Stop(string name) { if (playing == name) playing = null; }
        public void Rewind() { }
        public void Rewind(string name) { }
        public void Sample() { }
        public void AddClip(AnimationClip clip, string newName) { states[newName] = new AnimationState { clip = clip, name = newName }; }
        public void AddClip(AnimationClip clip, string newName, int firstFrame, int lastFrame) => AddClip(clip, newName);
        public void RemoveClip(string clipName) { states.Remove(clipName); }
        public void RemoveClip(AnimationClip clip) { foreach (var k in states.Where(kv => kv.Value.clip == clip).Select(kv => kv.Key).ToList()) states.Remove(k); }
        public int GetClipCount() => states.Count;
        public AnimationClip GetClip(string name) => this[name]?.clip;
        public IEnumerator GetEnumerator() => states.Values.GetEnumerator();
    }

    // ---- Video ----

    namespace Video
    {
        public enum VideoSource { VideoClip, Url }
        public enum VideoRenderMode { CameraFarPlane, CameraNearPlane, RenderTexture, MaterialOverride, APIOnly }
        public enum VideoAudioOutputMode { None, AudioSource, Direct, APIOnly }
        public enum VideoAspectRatio { NoScaling, FitVertically, FitHorizontally, FitInside, FitOutside, Stretch }
        public enum Video3DLayout { No3D, SideBySide3D, OverUnder3D }

        public class VideoClip : Object
        {
            public double length => 0;
            public ulong frameCount => 0;
            public double frameRate => 0;
            public uint width => 0;
            public uint height => 0;
            public ushort audioTrackCount => 0;
            public string originalPath => "";
        }

        // No video decoding in this layer: the state is kept, Play does nothing and warns once.
        public class VideoPlayer : Behaviour
        {
            public delegate void EventHandler(VideoPlayer source);
            public delegate void ErrorEventHandler(VideoPlayer source, string message);
            public event EventHandler prepareCompleted;
            public event EventHandler loopPointReached;
            public event EventHandler started;
            public event ErrorEventHandler errorReceived;
            public event EventHandler seekCompleted;
            public event EventHandler frameReady;

            public VideoSource source { get; set; } = VideoSource.VideoClip;
            public VideoClip clip { get; set; }
            public string url { get; set; } = "";
            public VideoRenderMode renderMode { get; set; } = VideoRenderMode.CameraFarPlane;
            public RenderTexture targetTexture { get; set; }
            public Camera targetCamera { get; set; }
            public Renderer targetMaterialRenderer { get; set; }
            public string targetMaterialProperty { get; set; } = "_MainTex";
            public VideoAspectRatio aspectRatio { get; set; } = VideoAspectRatio.FitInside;
            public VideoAudioOutputMode audioOutputMode { get; set; } = VideoAudioOutputMode.Direct;
            public bool playOnAwake { get; set; } = true;
            public bool waitForFirstFrame { get; set; } = true;
            public bool isLooping { get; set; }
            public bool skipOnDrop { get; set; } = true;
            public float playbackSpeed { get; set; } = 1f;
            public float targetCameraAlpha { get; set; } = 1f;
            public bool sendFrameReadyEvents { get; set; }
            public bool isPlaying { get; private set; }
            public bool isPaused { get; private set; }
            public bool isPrepared { get; private set; }
            public bool canSetTime => true;
            public bool canStep => false;
            public bool canSetSkipOnDrop => true;
            public bool canSetPlaybackSpeed => true;
            public double time { get; set; }
            public long frame { get; set; }
            public ulong frameCount => clip != null ? clip.frameCount : 0;
            public float frameRate => (float)(clip?.frameRate ?? 0);
            public double length => clip?.length ?? 0;
            public uint width => clip?.width ?? 0;
            public uint height => clip?.height ?? 0;
            public ushort audioTrackCount => 0;
            public Texture texture => targetTexture;

            public void Prepare() { isPrepared = true; prepareCompleted?.Invoke(this); }
            public void Play() { UnityStub.Called("VideoPlayer.Play (no video decoder in this layer)"); isPlaying = true; isPaused = false; started?.Invoke(this); }
            public void Pause() { isPaused = true; isPlaying = false; }
            public void Stop() { isPlaying = false; isPaused = false; time = 0; }
            public void StepForward() { }
            public ushort GetAudioChannelCount(ushort trackIndex) => 0;
            public uint GetAudioSampleRate(ushort trackIndex) => 0;
            public string GetAudioLanguageCode(ushort trackIndex) => "";
            public void SetDirectAudioVolume(ushort trackIndex, float volume) { }
            public float GetDirectAudioVolume(ushort trackIndex) => 1f;
            public void SetDirectAudioMute(ushort trackIndex, bool mute) { }
            public bool GetDirectAudioMute(ushort trackIndex) => false;
            public void EnableAudioTrack(ushort trackIndex, bool enabled) { }
            public bool IsAudioTrackEnabled(ushort trackIndex) => false;
            public void SetTargetAudioSource(ushort trackIndex, AudioSource source) { }
            public AudioSource GetTargetAudioSource(ushort trackIndex) => null;
        }
    }
}
