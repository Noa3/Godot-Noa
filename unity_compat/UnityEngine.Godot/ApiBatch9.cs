// RenderSettings and the Universal render pipeline's volume components, applied to the scene's Godot Environment.
// Members follow Unity's public documentation; nothing is copied from Unity.
using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    public enum FogMode { Linear = 1, Exponential = 2, ExponentialSquared = 3 }

    internal static class SceneEnvironment
    {
        // The Environment of the first WorldEnvironment in the scene (made when there is none).
        public static Godot.Environment Get()
        {
            var tree = UnityRuntime.Tree;
            var scene = tree?.CurrentScene;
            if (scene == null) return null;
            var we = Find(scene);
            if (we == null)
            {
                we = new Godot.WorldEnvironment { Name = "WorldEnvironment", Environment = new Godot.Environment() };
                scene.AddChild(we);
            }
            return we.Environment ?? (we.Environment = new Godot.Environment());
        }

        static Godot.WorldEnvironment Find(Godot.Node n)
        {
            if (n is Godot.WorldEnvironment w) return w;
            foreach (var c in n.GetChildren()) { var f = Find(c); if (f != null) return f; }
            return null;
        }

        static Godot.Color G(Color c) => new Godot.Color(c.r, c.g, c.b, c.a);

        public static void Apply(Action<Godot.Environment> a)
        {
            var e = Get();
            if (e != null) a(e);
        }

        public static void Ambient(Rendering.AmbientMode mode, Color flat, Color sky, float intensity) => Apply(e =>
        {
            if (mode == Rendering.AmbientMode.Skybox) { e.AmbientLightSource = Godot.Environment.AmbientSource.Sky; }
            else
            {
                e.AmbientLightSource = Godot.Environment.AmbientSource.Color;
                e.AmbientLightColor = G(mode == Rendering.AmbientMode.Trilight ? sky : flat);
            }
            e.AmbientLightEnergy = intensity;
        });
    }

    public static class RenderSettings
    {
        static Rendering.AmbientMode ambMode = Rendering.AmbientMode.Skybox;
        static Color ambLight = new Color(0.2f, 0.2f, 0.2f, 1f), ambSky = new Color(0.2f, 0.2f, 0.2f, 1f);
        static float ambIntensity = 1f;
        static void Amb() => SceneEnvironment.Ambient(ambMode, ambLight, ambSky, ambIntensity);

        public static Rendering.AmbientMode ambientMode { get => ambMode; set { ambMode = value; Amb(); } }
        public static Color ambientLight { get => ambLight; set { ambLight = value; Amb(); } }
        public static Color ambientSkyColor { get => ambSky; set { ambSky = value; Amb(); } }
        public static Color ambientEquatorColor { get; set; } = new Color(0.2f, 0.2f, 0.2f, 1f);
        public static Color ambientGroundColor { get; set; } = new Color(0.2f, 0.2f, 0.2f, 1f);
        public static float ambientIntensity { get => ambIntensity; set { ambIntensity = value; Amb(); } }

        static bool fogOn;
        static Color fogCol = new Color(0.5f, 0.5f, 0.5f, 1f);
        static float fogDens = 0.01f, fogStart, fogEnd = 300f;
        static FogMode fogM = FogMode.ExponentialSquared;
        static void Fog() => SceneEnvironment.Apply(e =>
        {
            e.FogEnabled = fogOn;
            e.FogLightColor = new Godot.Color(fogCol.r, fogCol.g, fogCol.b, 1f);
            // Godot's fog density is the exponential one; Linear fog is approximated by the density at the end distance.
            e.FogDensity = fogM == FogMode.Linear ? 3f / Mathf.Max(1f, fogEnd) : fogDens;
        });
        public static bool fog { get => fogOn; set { fogOn = value; Fog(); } }
        public static Color fogColor { get => fogCol; set { fogCol = value; Fog(); } }
        public static float fogDensity { get => fogDens; set { fogDens = value; Fog(); } }
        public static float fogStartDistance { get => fogStart; set { fogStart = value; Fog(); } }
        public static float fogEndDistance { get => fogEnd; set { fogEnd = value; Fog(); } }
        public static FogMode fogMode { get => fogM; set { fogM = value; Fog(); } }

        static Material sky;
        public static Material skybox
        {
            get => sky;
            set
            {
                sky = value;
                SceneEnvironment.Apply(e =>
                {
                    if (value?.native is Godot.Material m) { e.Sky = new Godot.Sky { SkyMaterial = m }; e.BackgroundMode = Godot.Environment.BGMode.Sky; }
                    else e.BackgroundMode = Godot.Environment.BGMode.Color;
                });
            }
        }
        public static Light sun { get; set; }
        public static float reflectionIntensity { get; set; } = 1f;
        public static int reflectionBounces { get; set; } = 1;
        public static Rendering.DefaultReflectionMode defaultReflectionMode { get; set; }
        public static float haloStrength { get; set; } = 0.5f;
        public static float flareStrength { get; set; } = 1f;
        public static float flareFadeSpeed { get; set; } = 3f;
        public static Color subtractiveShadowColor { get; set; } = new Color(0.42f, 0.478f, 0.627f, 1f);
        public static Texture customReflectionTexture { get; set; }
    }
}

namespace UnityEngine.Rendering
{
    public class FloatParameter : VolumeParameter<float> { public FloatParameter(float v, bool o = false) : base(v, o) { } }
    public class ClampedFloatParameter : FloatParameter
    {
        public float min, max;
        public ClampedFloatParameter(float v, float min, float max, bool o = false) : base(v, o) { this.min = min; this.max = max; }
    }
    public class MinFloatParameter : FloatParameter { public float min; public MinFloatParameter(float v, float min, bool o = false) : base(v, o) { this.min = min; } }
    public class IntParameter : VolumeParameter<int> { public IntParameter(int v, bool o = false) : base(v, o) { } }
    public class ClampedIntParameter : IntParameter { public ClampedIntParameter(int v, int min, int max, bool o = false) : base(v, o) { } }
    public class BoolParameter : VolumeParameter<bool> { public BoolParameter(bool v, bool o = false) : base(v, o) { } }
    public class ColorParameter : VolumeParameter<Color>
    {
        public ColorParameter(Color v, bool hdr = false, bool showAlpha = false, bool showEyeDropper = true, bool o = false) : base(v, o) { }
    }
    public class Vector2Parameter : VolumeParameter<Vector2> { public Vector2Parameter(Vector2 v, bool o = false) : base(v, o) { } }
    public class Vector3Parameter : VolumeParameter<Vector3> { public Vector3Parameter(Vector3 v, bool o = false) : base(v, o) { } }
    public class TextureParameter : VolumeParameter<Texture> { public TextureParameter(Texture v, bool o = false) : base(v, o) { } }
}

namespace UnityEngine.Rendering.Universal
{
    // Volume components: parameter changes reach the scene's Environment (the importer maps volumes the same way).
    public class ColorAdjustments : VolumeComponent
    {
        public FloatParameter postExposure { get; } = new FloatParameter(0f);
        public ClampedFloatParameter contrast { get; } = new ClampedFloatParameter(0f, -100f, 100f);
        public ColorParameter colorFilter { get; } = new ColorParameter(Color.white);
        public ClampedFloatParameter hueShift { get; } = new ClampedFloatParameter(0f, -180f, 180f);
        public ClampedFloatParameter saturation { get; } = new ClampedFloatParameter(0f, -100f, 100f);

        public ColorAdjustments()
        {
            Action a = Apply;
            postExposure.changed = contrast.changed = saturation.changed = a;
        }

        void Apply() => SceneEnvironment.Apply(e =>
        {
            e.AdjustmentEnabled = true;
            e.AdjustmentContrast = 1f + contrast.value / 100f;
            e.AdjustmentSaturation = 1f + saturation.value / 100f;
            e.TonemapExposure = Mathf.Pow(2f, postExposure.value);
        });
    }

    public class Bloom : VolumeComponent
    {
        public MinFloatParameter threshold { get; } = new MinFloatParameter(0.9f, 0f);
        public MinFloatParameter intensity { get; } = new MinFloatParameter(0f, 0f);
        public ClampedFloatParameter scatter { get; } = new ClampedFloatParameter(0.7f, 0f, 1f);
        public ColorParameter tint { get; } = new ColorParameter(Color.white);
        public Bloom()
        {
            Action a = Apply;
            threshold.changed = intensity.changed = scatter.changed = a;
        }
        void Apply() => SceneEnvironment.Apply(e =>
        {
            e.GlowEnabled = intensity.value > 0f;
            e.GlowIntensity = intensity.value;
            e.GlowHdrThreshold = threshold.value;
            e.GlowBloom = scatter.value * 0.2f;
        });
    }

    public class Vignette : VolumeComponent
    {
        public ColorParameter color { get; } = new ColorParameter(Color.black);
        public Vector2Parameter center { get; } = new Vector2Parameter(new Vector2(0.5f, 0.5f));
        public ClampedFloatParameter intensity { get; } = new ClampedFloatParameter(0f, 0f, 1f);
        public ClampedFloatParameter smoothness { get; } = new ClampedFloatParameter(0.2f, 0.01f, 1f);
        public BoolParameter rounded { get; } = new BoolParameter(false);
    }

    public class ChromaticAberration : VolumeComponent { public ClampedFloatParameter intensity { get; } = new ClampedFloatParameter(0f, 0f, 1f); }
    public class FilmGrain : VolumeComponent { public ClampedFloatParameter intensity { get; } = new ClampedFloatParameter(0f, 0f, 1f); public ClampedFloatParameter response { get; } = new ClampedFloatParameter(0.8f, 0f, 1f); }
    public class LensDistortion : VolumeComponent { public ClampedFloatParameter intensity { get; } = new ClampedFloatParameter(0f, -1f, 1f); }
    public class PaniniProjection : VolumeComponent { public ClampedFloatParameter distance { get; } = new ClampedFloatParameter(0f, 0f, 1f); }
    public class MotionBlur : VolumeComponent { public ClampedFloatParameter intensity { get; } = new ClampedFloatParameter(0f, 0f, 1f); }
    public class WhiteBalance : VolumeComponent { public ClampedFloatParameter temperature { get; } = new ClampedFloatParameter(0f, -100f, 100f); public ClampedFloatParameter tint { get; } = new ClampedFloatParameter(0f, -100f, 100f); }
    public class DepthOfField : VolumeComponent { public MinFloatParameter focusDistance { get; } = new MinFloatParameter(10f, 0.1f); public ClampedFloatParameter aperture { get; } = new ClampedFloatParameter(5.6f, 1f, 32f); public ClampedFloatParameter focalLength { get; } = new ClampedFloatParameter(50f, 1f, 300f); }
}
