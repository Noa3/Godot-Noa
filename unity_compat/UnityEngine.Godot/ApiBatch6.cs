// Rendering-side API that big Unity projects reference and that has no counterpart behind it here: the Volume framework and the
// Universal render pipeline's 2D light as state-only types, command buffers as no-ops, asset bundles that report "not available",
// gradient usage and audio resources. Nothing here copies Unity code; the members follow Unity's public documentation.
using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    public enum AudioRolloffMode { Logarithmic = 0, Linear = 1, Custom = 2 }

    [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)]
    public sealed class GradientUsageAttribute : PropertyAttribute
    {
        public bool hdr { get; }
        public Rendering.ColorSpaceHint colorSpace { get; }
        public GradientUsageAttribute(bool hdr) { this.hdr = hdr; }
        public GradientUsageAttribute(bool hdr, Rendering.ColorSpaceHint colorSpace) { this.hdr = hdr; this.colorSpace = colorSpace; }
    }

    // Unity's AssetBundle loads packed content at run time. Packed bundles are not part of an imported project.
    public class AssetBundle : Object
    {
        public static AssetBundle LoadFromFile(string path) { Debug.LogWarning("AssetBundle.LoadFromFile is not available: " + path); return null; }
        public static AssetBundle LoadFromFile(string path, uint crc) => LoadFromFile(path);
        public static AssetBundleCreateRequest LoadFromFileAsync(string path) => new AssetBundleCreateRequest { assetBundle = LoadFromFile(path) };
        public static AssetBundle LoadFromMemory(byte[] binary) => null;
        public static IEnumerable<AssetBundle> GetAllLoadedAssetBundles() => Enumerable.Empty<AssetBundle>();
        public bool isStreamedSceneAssetBundle => false;
        public T LoadAsset<T>(string name) where T : Object => null;
        public Object LoadAsset(string name) => null;
        public bool Contains(string name) => false;
        public string[] GetAllAssetNames() => new string[0];
        public void Unload(bool unloadAllLoadedObjects) { }
        public static void UnloadAllAssetBundles(bool unloadAllObjects) { }
    }
    public class AssetBundleCreateRequest : AsyncOperation { public AssetBundle assetBundle { get; internal set; } }
}

namespace UnityEngine.Audio
{
    // The base of AudioClip and of the Unity 6 audio containers: anything an AudioSource can play.
    public class AudioResource : Object { }
}

namespace UnityEngine.Rendering
{
    public enum GradientUsage { Perceptual = 0, Linear = 1 }
    public enum ColorSpaceHint { Gamma = 0, Linear = 1 }

    public enum BuiltinRenderTextureType { None = 0, CurrentActive = 1, CameraTarget = 2, Depth = 3, DepthNormals = 4, ResolvedDepth = 5, PrepassNormalsSpec = 7, PrepassLight = 8, MotionVectors = 14 }

    public readonly struct RenderTargetIdentifier : IEquatable<RenderTargetIdentifier>
    {
        readonly object target;
        public RenderTargetIdentifier(BuiltinRenderTextureType type) { target = type; }
        public RenderTargetIdentifier(string name) { target = name; }
        public RenderTargetIdentifier(int nameID) { target = nameID; }
        public RenderTargetIdentifier(Texture tex) { target = tex; }
        public static implicit operator RenderTargetIdentifier(BuiltinRenderTextureType type) => new RenderTargetIdentifier(type);
        public static implicit operator RenderTargetIdentifier(string name) => new RenderTargetIdentifier(name);
        public static implicit operator RenderTargetIdentifier(int nameID) => new RenderTargetIdentifier(nameID);
        public static implicit operator RenderTargetIdentifier(Texture tex) => new RenderTargetIdentifier(tex);
        public bool Equals(RenderTargetIdentifier other) => Equals(target, other.target);
        public override bool Equals(object obj) => obj is RenderTargetIdentifier o && Equals(o);
        public override int GetHashCode() => target?.GetHashCode() ?? 0;
    }

    // Recorded rendering commands. The engine's renderer is not driven by them: they are accepted and ignored.
    public class CommandBuffer : IDisposable
    {
        public string name { get; set; } = "";
        public int sizeInBytes => 0;
        public void Clear() { }
        public void Release() { }
        public void Dispose() { }
        public void Blit(RenderTargetIdentifier source, RenderTargetIdentifier dest) { }
        public void Blit(RenderTargetIdentifier source, RenderTargetIdentifier dest, Material mat) { }
        public void Blit(RenderTargetIdentifier source, RenderTargetIdentifier dest, Material mat, int pass) { }
        public void SetRenderTarget(RenderTargetIdentifier rt) { }
        public void ClearRenderTarget(bool clearDepth, bool clearColor, Color backgroundColor) { }
        public void SetGlobalTexture(string name, RenderTargetIdentifier value) { }
        public void SetGlobalTexture(int nameID, RenderTargetIdentifier value) { }
        public void SetGlobalFloat(string name, float value) { }
        public void SetGlobalVector(string name, Vector4 value) { }
        public void SetGlobalColor(string name, Color value) { }
        public void GetTemporaryRT(int nameID, int width, int height) { }
        public void GetTemporaryRT(int nameID, int width, int height, int depthBuffer) { }
        public void ReleaseTemporaryRT(int nameID) { }
        public void DrawMesh(Mesh mesh, Matrix4x4 matrix, Material material) { }
        public void DrawMesh(Mesh mesh, Matrix4x4 matrix, Material material, int submeshIndex, int shaderPass) { }
        public void DrawRenderer(Renderer renderer, Material material) { }
        public void BeginSample(string name) { }
        public void EndSample(string name) { }
    }

    public enum CameraEvent { BeforeDepthTexture, AfterDepthTexture, BeforeForwardOpaque, AfterForwardOpaque, BeforeImageEffects, AfterImageEffects, AfterEverything }

    public abstract class VolumeComponent : ScriptableObject
    {
        public bool active { get; set; } = true;
    }

    public class VolumeParameter<T>
    {
        T stored;
        internal Action changed;
        public T value { get => stored; set { stored = value; changed?.Invoke(); } }
        public bool overrideState { get; set; }
        public VolumeParameter() { }
        public VolumeParameter(T value, bool overrideState = false) { stored = value; this.overrideState = overrideState; }
        public static implicit operator T(VolumeParameter<T> p) => p.value;
        public void Override(T x) { value = x; overrideState = true; }
    }

    public class VolumeProfile : ScriptableObject
    {
        public List<VolumeComponent> components = new List<VolumeComponent>();
        public bool Has<T>() where T : VolumeComponent => components.OfType<T>().Any();
        public bool TryGet<T>(out T component) where T : VolumeComponent { component = components.OfType<T>().FirstOrDefault(); return component != null; }
        public T Add<T>(bool overrides = false) where T : VolumeComponent, new() { var c = new T(); components.Add(c); return c; }
        public void Remove<T>() where T : VolumeComponent => components.RemoveAll(c => c is T);
    }

    // State only: the importer does not blend volumes into the environment.
    public class Volume : MonoBehaviour
    {
        public bool isGlobal { get; set; } = true;
        public float weight { get; set; } = 1f;
        public float priority { get; set; }
        public float blendDistance { get; set; }
        public VolumeProfile sharedProfile { get; set; }
        VolumeProfile own;
        public VolumeProfile profile { get => own ?? (own = sharedProfile != null ? sharedProfile : new VolumeProfile()); set => own = value; }
        public bool HasInstantiatedProfile() => own != null;
    }
}

namespace UnityEngine.Rendering.Universal
{
    // The 2D light of the Universal render pipeline. State is kept; when the object has a Godot 2D light it is driven too.
    public class Light2D : Behaviour
    {
        public enum LightType { Parametric = 0, Freeform = 1, Sprite = 2, Point = 3, Global = 4 }
        public enum NormalMapQuality { Disabled = 2, Fast = 0, Accurate = 1 }

        Godot.Light2D L => gameObject.node as Godot.Light2D ?? gameObject.node.GetChildren().OfType<Godot.Light2D>().FirstOrDefault();

        public LightType lightType { get; set; } = LightType.Point;
        float intensityValue = 1f;
        public float intensity { get => L?.Energy ?? intensityValue; set { intensityValue = value; if (L != null) L.Energy = value; } }
        Color colorValue = Color.white;
        public Color color { get => colorValue; set { colorValue = value; if (L != null) L.Color = new Godot.Color(value.r, value.g, value.b, value.a); } }
        public float pointLightInnerRadius { get; set; }
        public float pointLightOuterRadius { get; set; } = 1f;
        public float pointLightInnerAngle { get; set; } = 360f;
        public float pointLightOuterAngle { get; set; } = 360f;
        public float falloffIntensity { get; set; } = 0.5f;
        public bool shadowsEnabled { get => L?.ShadowEnabled ?? false; set { if (L != null) L.ShadowEnabled = value; } }
        public float shadowIntensity { get; set; } = 0.75f;
        public float volumeIntensity { get; set; }
        public bool volumetricEnabled { get; set; }
        public NormalMapQuality normalMapQuality { get; set; } = NormalMapQuality.Disabled;
        public int blendStyleIndex { get; set; }
        public int lightOrder { get; set; }
        public bool overlapOperation { get; set; }
        public Sprite lightCookieSprite { get; set; }
        public int[] targetSortingLayers { get; set; } = new int[0];
        public Vector3[] shapePath { get; set; } = new Vector3[0];

        // GetComponent<Light2D>() on an imported object: the Godot 2D light the importer made for it.
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void RegisterWithGameObject()
        {
            GameObject.RegisterBuiltin(typeof(Light2D), go =>
            {
                if (go.Node is Godot.Light2D) return new Light2D();
                foreach (var child in go.Node.GetChildren()) if (child is Godot.Light2D) return new Light2D();
                return null;
            });
        }
    }

    public class UniversalAdditionalCameraData : MonoBehaviour
    {
        public bool renderPostProcessing { get; set; }
        public bool renderShadows { get; set; } = true;
        public bool requiresDepthTexture { get; set; }
        public bool requiresColorTexture { get; set; }
        public int antialiasingQuality { get; set; }
        public bool stopNaN { get; set; }
        public bool dithering { get; set; }
    }

    public class UniversalAdditionalLightData : MonoBehaviour
    {
        public bool usePipelineSettings { get; set; } = true;
        public float lightCookieSize { get; set; }
    }
}
