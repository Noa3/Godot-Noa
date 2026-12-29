// Small API pieces that other projects' scripts call and that need no Godot node: Shader, QualitySettings, JsonUtility,
// the 3D joint components (state only, apart from HingeJoint) and a few enums.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Text.Json;
using System.Text.Json.Serialization.Metadata;

namespace UnityEngine
{
    public enum TextAnchor { UpperLeft, UpperCenter, UpperRight, MiddleLeft, MiddleCenter, MiddleRight, LowerLeft, LowerCenter, LowerRight }
    public partial class Shader : Object
    {
        public static Shader Find(string name) => new Shader { name = name };
        static readonly System.Collections.Generic.Dictionary<int, string> propertyNames = new System.Collections.Generic.Dictionary<int, string>();
        public static int PropertyToID(string name) { int id = name.GetHashCode(); lock (propertyNames) propertyNames[id] = name; return id; }
        public static string IdToName(int id) { lock (propertyNames) return propertyNames.TryGetValue(id, out var n) ? n : "_" + id; }
        public static void EnableKeyword(string keyword) { }
        public static void DisableKeyword(string keyword) { }
        // Globals are kept so that scripts can read back what they set; shaders of the converted project do not see them.
        static readonly Dictionary<string, object> globals = new Dictionary<string, object>();
        static T GetGlobal<T>(string name) => globals.TryGetValue(name, out var v) && v is T t ? t : default;
        public static void SetGlobalFloat(string name, float value) { globals[name] = value; }
        public static void SetGlobalFloat(int id, float value) { globals["#" + id] = value; }
        public static void SetGlobalInt(string name, int value) { globals[name] = value; }
        public static void SetGlobalInteger(string name, int value) { globals[name] = value; }
        public static void SetGlobalColor(string name, Color value) { globals[name] = value; }
        public static void SetGlobalColor(int id, Color value) { globals["#" + id] = value; }
        public static void SetGlobalVector(string name, Vector4 value) { globals[name] = value; }
        public static void SetGlobalVector(int id, Vector4 value) { globals["#" + id] = value; }
        public static void SetGlobalTexture(string name, Texture value) { globals[name] = value; }
        public static void SetGlobalTexture(int id, Texture value) { globals["#" + id] = value; }
        public static void SetGlobalMatrix(string name, Matrix4x4 value) { globals[name] = value; }
        public static void SetGlobalBuffer(string name, object value) { globals[name] = value; }
        public static float GetGlobalFloat(string name) => GetGlobal<float>(name);
        public static float GetGlobalFloat(int id) => GetGlobal<float>("#" + id);
        public static int GetGlobalInt(string name) => GetGlobal<int>(name);
        public static Color GetGlobalColor(string name) => GetGlobal<Color>(name);
        public static Vector4 GetGlobalVector(string name) => GetGlobal<Vector4>(name);
        public static Texture GetGlobalTexture(string name) => GetGlobal<Texture>(name);
        public static Matrix4x4 GetGlobalMatrix(string name) => GetGlobal<Matrix4x4>(name);
        public static bool IsKeywordEnabled(string keyword) => false;
        public bool isSupported => true;
    }

    public enum ShadowQuality { Disable, HardOnly, All }
    public enum ShadowResolution { Low, Medium, High, VeryHigh }
    public enum AnisotropicFiltering { Disable, Enable, ForceEnable }

    public static class QualitySettings
    {
        static int level = 2;
        static readonly string[] levelNames = { "Very Low", "Low", "Medium", "High", "Very High", "Ultra" };
        public static int vSyncCount
        {
            get => Godot.DisplayServer.WindowGetVsyncMode() == Godot.DisplayServer.VSyncMode.Disabled ? 0 : 1;
            set => Godot.DisplayServer.WindowSetVsyncMode(value > 0 ? Godot.DisplayServer.VSyncMode.Enabled : Godot.DisplayServer.VSyncMode.Disabled);
        }
        public static int antiAliasing { get; set; }
        public static int pixelLightCount { get; set; } = 4;
        public static ShadowQuality shadows { get; set; } = ShadowQuality.All;
        public static ShadowResolution shadowResolution { get; set; } = ShadowResolution.High;
        public static float shadowDistance { get; set; } = 50f;
        public static int shadowCascades { get; set; } = 4;
        public static float lodBias { get; set; } = 1f;
        public static int maximumLODLevel { get; set; }
        public static int masterTextureLimit { get; set; }
        public static int globalTextureMipmapLimit { get; set; }
        public static AnisotropicFiltering anisotropicFiltering { get; set; } = AnisotropicFiltering.Enable;
        public static bool realtimeReflectionProbes { get; set; } = true;
        public static bool softParticles { get; set; } = true;
        public static bool billboardsFaceCameraPosition { get; set; } = true;
        public static int maxQueuedFrames { get; set; } = 2;
        public static string[] names => levelNames;
        public static int GetQualityLevel() => level;
        public static void SetQualityLevel(int index, bool applyExpensiveChanges = true) => level = Mathf.Clamp(index, 0, levelNames.Length - 1);
        public static void IncreaseLevel(bool applyExpensiveChanges = false) => SetQualityLevel(level + 1);
        public static void DecreaseLevel(bool applyExpensiveChanges = false) => SetQualityLevel(level - 1);
    }

    // Serializes the public fields of a class or struct (and [SerializeField] fields are not covered), like Unity's JsonUtility.
    public static class JsonUtility
    {
        static readonly JsonSerializerOptions plain = Make(false), pretty = Make(true);
        static JsonSerializerOptions Make(bool indent)
        {
            var resolver = new DefaultJsonTypeInfoResolver();
            resolver.Modifiers.Add(info =>
            {
                if (info.Kind != JsonTypeInfoKind.Object) return;
                for (int i = info.Properties.Count - 1; i >= 0; i--)
                    if (info.Properties[i].AttributeProvider is PropertyInfo) info.Properties.RemoveAt(i);
            });
            return new JsonSerializerOptions { IncludeFields = true, WriteIndented = indent, TypeInfoResolver = resolver, NumberHandling = System.Text.Json.Serialization.JsonNumberHandling.AllowNamedFloatingPointLiterals };
        }
        public static string ToJson(object obj) => ToJson(obj, false);
        public static string ToJson(object obj, bool prettyPrint) => obj == null ? "" : JsonSerializer.Serialize(obj, obj.GetType(), prettyPrint ? pretty : plain);
        public static T FromJson<T>(string json) => (T)FromJson(json, typeof(T));
        public static object FromJson(string json, Type type) => string.IsNullOrWhiteSpace(json) ? Activator.CreateInstance(type) : JsonSerializer.Deserialize(json, type, plain);
        public static void FromJsonOverwrite(string json, object objectToOverwrite)
        {
            var src = FromJson(json, objectToOverwrite.GetType());
            foreach (var f in objectToOverwrite.GetType().GetFields(BindingFlags.Public | BindingFlags.Instance)) f.SetValue(objectToOverwrite, f.GetValue(src));
        }
    }

    public class AudioListener : Behaviour
    {
        public static float volume { get; set; } = 1f;
        public static bool pause { get; set; }
        public static AudioListener Find(GameObject go) => null;
        // The spectrum of the master bus when the engine's analyzer is on it; zeros otherwise.
        public static void GetSpectrumData(float[] samples, int channel, FFTWindow window)
        {
            Array.Clear(samples, 0, samples.Length);
        }
        public static float[] GetSpectrumData(int numSamples, int channel, FFTWindow window) => new float[numSamples];
        public static void GetOutputData(float[] samples, int channel) { Array.Clear(samples, 0, samples.Length); }
        public static float[] GetOutputData(int numSamples, int channel) => new float[numSamples];
    }

    public enum AnimatorControllerParameterType { Float = 1, Int = 3, Bool = 4, Trigger = 9 }
    public class AnimatorControllerParameter
    {
        public string name;
        public AnimatorControllerParameterType type;
        public float defaultFloat;
        public int defaultInt;
        public bool defaultBool;
        public int nameHash => Animator.StringToHash(name ?? "");
    }

    public partial class Animator
    {
        // The parameters of the animation tree ("parameters/<name>" properties that are not state machine playbacks).
        public AnimatorControllerParameter[] parameters
        {
            get
            {
                var list = new List<AnimatorControllerParameter>();
                var tree = Tree;
                if (tree == null) return list.ToArray();
                foreach (var d in tree.GetPropertyList())
                {
                    var n = d["name"].AsString();
                    if (!n.StartsWith("parameters/") || n.Contains("playback") || n.Contains("current") || n.Contains("seek")) continue;
                    var v = tree.Get(n);
                    var type = v.VariantType == Godot.Variant.Type.Bool ? AnimatorControllerParameterType.Bool
                        : v.VariantType == Godot.Variant.Type.Int ? AnimatorControllerParameterType.Int : AnimatorControllerParameterType.Float;
                    list.Add(new AnimatorControllerParameter { name = n.Substring("parameters/".Length), type = type });
                }
                return list.ToArray();
            }
        }
        public int parameterCount => parameters.Length;
    }

    // ---- 3D joints. The importer converts HingeJoint; the others keep their settings only ----

    public enum ConfigurableJointMotion { Locked, Limited, Free }
    public enum JointDriveMode { None = 0, Position = 1, Velocity = 2, PositionAndVelocity = 3 }
    public enum RotationDriveMode { XYAndZ, Slerp }
    public enum JointProjectionMode { None, PositionAndRotation, ConfigurableJointMotion }
    [Serializable] public struct SoftJointLimit { public float limit, bounciness, contactDistance; }
    [Serializable] public struct SoftJointLimitSpring { public float spring, damper; }
    [Serializable] public struct JointDrive { public float positionSpring, positionDamper, maximumForce; public JointDriveMode mode; }
    [Serializable] public struct JointSpring { public float spring, damper, targetPosition; }
    [Serializable] public struct JointLimits { public float min, max, bounciness, bounceMinVelocity, contactDistance; }
    [Serializable] public struct JointMotor { public float targetVelocity, force; public bool freeSpin; }

    public abstract class Joint : Component
    {
        public Rigidbody connectedBody { get; set; }
        public bool autoConfigureConnectedAnchor { get; set; } = true;
        public Vector3 anchor { get; set; }
        public Vector3 connectedAnchor { get; set; }
        public Vector3 axis { get; set; } = Vector3.right;
        public float breakForce { get; set; } = float.PositiveInfinity;
        public float breakTorque { get; set; } = float.PositiveInfinity;
        public bool enableCollision { get; set; }
        public bool enablePreprocessing { get; set; } = true;
        public Rigidbody attachedRigidbody => gameObject.GetComponent<Rigidbody>();
    }
    public class FixedJoint : Joint { }
    public class SpringJoint : Joint { public float spring { get; set; } public float damper { get; set; } public float minDistance { get; set; } public float maxDistance { get; set; } public float tolerance { get; set; } }
    public class CharacterJoint : Joint
    {
        public Vector3 swingAxis { get; set; } = Vector3.up;
        public SoftJointLimitSpring twistLimitSpring { get; set; }
        public SoftJointLimitSpring swingLimitSpring { get; set; }
        public SoftJointLimit lowTwistLimit { get; set; }
        public SoftJointLimit highTwistLimit { get; set; }
        public SoftJointLimit swing1Limit { get; set; }
        public SoftJointLimit swing2Limit { get; set; }
        public bool enableProjection { get; set; }
    }
    public class ConfigurableJoint : Joint
    {
        public Vector3 secondaryAxis { get; set; } = Vector3.up;
        public ConfigurableJointMotion xMotion { get; set; }
        public ConfigurableJointMotion yMotion { get; set; }
        public ConfigurableJointMotion zMotion { get; set; }
        public ConfigurableJointMotion angularXMotion { get; set; }
        public ConfigurableJointMotion angularYMotion { get; set; }
        public ConfigurableJointMotion angularZMotion { get; set; }
        public SoftJointLimit linearLimit { get; set; }
        public SoftJointLimitSpring linearLimitSpring { get; set; }
        public SoftJointLimit lowAngularXLimit { get; set; }
        public SoftJointLimit highAngularXLimit { get; set; }
        public SoftJointLimit angularYLimit { get; set; }
        public SoftJointLimit angularZLimit { get; set; }
        public SoftJointLimitSpring angularXLimitSpring { get; set; }
        public SoftJointLimitSpring angularYZLimitSpring { get; set; }
        public Vector3 targetPosition { get; set; }
        public Vector3 targetVelocity { get; set; }
        public Quaternion targetRotation { get; set; } = Quaternion.identity;
        public Vector3 targetAngularVelocity { get; set; }
        public JointDrive xDrive { get; set; }
        public JointDrive yDrive { get; set; }
        public JointDrive zDrive { get; set; }
        public JointDrive angularXDrive { get; set; }
        public JointDrive angularYZDrive { get; set; }
        public JointDrive slerpDrive { get; set; }
        public RotationDriveMode rotationDriveMode { get; set; }
        public JointProjectionMode projectionMode { get; set; }
        public float projectionDistance { get; set; } = 0.1f;
        public float projectionAngle { get; set; } = 180f;
        public bool configuredInWorldSpace { get; set; }
        public bool swapBodies { get; set; }
    }
    public class HingeJoint : Joint
    {
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(HingeJoint), go => go.node.GetChildren().Any(c => c is Godot.HingeJoint3D) ? new HingeJoint() : null);
        Godot.Node J => gameObject.node.GetChildren().FirstOrDefault(c => c is Godot.HingeJoint3D);
        public bool useLimits { get => J != null && (bool)J.Get("angular_limit/enable"); set => J?.Set("angular_limit/enable", value); }
        public bool useMotor { get => J != null && (bool)J.Get("motor/enable"); set => J?.Set("motor/enable", value); }
        public JointMotor motor { get; set; }
        public JointLimits limits { get; set; }
        public JointSpring spring { get; set; }
        public bool useSpring { get; set; }
    }
}
