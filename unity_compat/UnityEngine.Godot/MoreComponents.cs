// Components that other projects use a lot and that the importer already maps to Godot nodes:
// NavMeshAgent (NavigationMover3D), ParticleSystem (GPUParticles3D/CPUParticles3D), LineRenderer,
// 2D joints and AnimatorStateInfo. Modules the C# glue does not know are reached by name (Call/Get/Set).
using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    public struct AnimatorStateInfo
    {
        internal string stateName;
        public float normalizedTime { get; internal set; }
        public float length { get; internal set; }
        public float speed { get; internal set; }
        public int shortNameHash => Animator.StringToHash(stateName ?? "");
        public int fullPathHash => shortNameHash;
        public bool loop { get; internal set; }
        public bool IsName(string name) => stateName == name;
        public bool IsTag(string tag) => false;
    }

    public partial class Animator
    {
        public AnimatorStateInfo GetCurrentAnimatorStateInfo(int layerIndex)
        {
            string current = null;
            var pb = Playback();
            if (pb != null) current = pb.GetCurrentNode();
            return new AnimatorStateInfo { stateName = current, speed = 1f, normalizedTime = pb != null ? (float)(pb.GetCurrentPlayPosition() / Math.Max(0.0001, pb.GetCurrentLength())) : 0f, length = pb != null ? (float)pb.GetCurrentLength() : 0f };
        }
        public AnimatorStateInfo GetNextAnimatorStateInfo(int layerIndex) => default;
        public bool IsInTransition(int layerIndex) => Playback()?.GetFadingFromNode().ToString() is string s && s.Length > 0;
    }

    public enum NavMeshPathStatus { PathComplete, PathPartial, PathInvalid }

    public class NavMeshAgent : Behaviour
    {
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() =>
            GameObject.RegisterBuiltin(typeof(NavMeshAgent), go => Mover(go) != null ? new NavMeshAgent() : null);

        static Godot.Node Mover(GameObject go)
        {
            foreach (var c in go.node.GetChildren()) if (c.GetClass() == "NavigationMover3D") return c;
            return go.node.GetClass() == "NavigationMover3D" ? go.node : null;
        }
        Godot.Node M => Mover(gameObject);
        public float speed { get => (float)(M?.Get("speed") ?? 0f); set => M?.Set("speed", value); }
        public float angularSpeed { get => (float)(M?.Get("angular_speed") ?? 0f); set => M?.Set("angular_speed", value); }
        public float acceleration { get => (float)(M?.Get("acceleration") ?? 0f); set => M?.Set("acceleration", value); }
        public float stoppingDistance { get => (float)(M?.Get("stopping_distance") ?? 0f); set => M?.Set("stopping_distance", value); }
        public bool autoBraking { get => (bool)(M?.Get("auto_braking") ?? true); set => M?.Set("auto_braking", value); }
        public bool isStopped { get => (bool)(M?.Get("stopped") ?? false); set => M?.Set("stopped", value); }
        public bool updatePosition { get => (bool)(M?.Get("update_position") ?? true); set => M?.Set("update_position", value); }
        public bool updateRotation { get => (bool)(M?.Get("update_rotation") ?? true); set => M?.Set("update_rotation", value); }
        public bool isOnNavMesh => M != null;
        public bool SetDestination(Vector3 target) { M?.Call("set_destination", UnityConvert.ToGodot(target)); return M != null; }
        public Vector3 destination { get => M == null ? Vector3.zero : UnityConvert.ToUnity((Godot.Vector3)M.Call("get_destination")); set => SetDestination(value); }
        public void ResetPath() => M?.Call("reset_path");
        public bool Warp(Vector3 position) { gameObject.transform.position = position; return true; }
        public bool hasPath => M != null && (bool)M.Call("has_path");
        public float remainingDistance => M == null ? 0f : (float)M.Call("get_remaining_distance");
        public bool pathPending => false;
        public Vector3 velocity => M == null ? Vector3.zero : UnityConvert.ToUnity((Godot.Vector3)M.Call("get_current_velocity"));
        public Vector3 desiredVelocity => velocity;
        public NavMeshPathStatus pathStatus => hasPath ? NavMeshPathStatus.PathComplete : NavMeshPathStatus.PathInvalid;
        public float radius { get; set; } = 0.5f;
        public float height { get; set; } = 2f;
        public int areaMask { get; set; } = -1;
        public void Move(Vector3 offset) => gameObject.transform.position += offset;
        public void Stop() => isStopped = true;
        public void Resume() => isStopped = false;
    }

    public partial class ParticleSystem : Component
    {
        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() =>
            GameObject.RegisterBuiltin(typeof(ParticleSystem), go => Find(go) != null ? new ParticleSystem() : null);

        static Godot.Node Find(GameObject go)
        {
            if (go.node is Godot.GpuParticles3D || go.node is Godot.CpuParticles3D || go.node is Godot.GpuParticles2D || go.node is Godot.CpuParticles2D) return go.node;
            return go.node.GetChildren().FirstOrDefault(c => c is Godot.GpuParticles3D || c is Godot.CpuParticles3D || c is Godot.GpuParticles2D || c is Godot.CpuParticles2D);
        }
        Godot.Node P => Find(gameObject);
        public bool isPlaying => P != null && (bool)P.Get("emitting");
        public bool isEmitting => isPlaying;
        public bool isStopped => !isPlaying;
        public bool isPaused { get; private set; }
        public int particleCount => isPlaying ? (int)(P.Get("amount")) : 0;
        public float time { get; set; }
        public void Play() { Play(true); }
        public void Play(bool withChildren) { isPaused = false; P?.Set("emitting", true); }
        public void Stop() { P?.Set("emitting", false); }
        public void Stop(bool withChildren) => Stop();
        public void Stop(bool withChildren, ParticleSystemStopBehavior behavior) { P?.Set("emitting", false); if (behavior == ParticleSystemStopBehavior.StopEmittingAndClear) Clear(); }
        public void Pause() { isPaused = true; P?.Set("speed_scale", 0.0); }
        public void Clear() { P?.Call("restart"); P?.Set("emitting", false); }
        public void Emit(int count) { P?.Call("restart"); P?.Set("emitting", true); }
        public MainModule main { get; } = new MainModule();
        public EmissionModule emission { get; } = new EmissionModule();

        public struct MinMaxCurve
        {
            public float constant;
            public float constantMin, constantMax;
            public MinMaxCurve(float c) { constant = c; constantMin = c; constantMax = c; }
            public static implicit operator MinMaxCurve(float c) => new MinMaxCurve(c);
        }
        public class MainModule
        {
            public bool loop { get; set; } = true;
            public float duration { get; set; } = 5f;
            public MinMaxCurve startLifetime { get; set; } = 5f;
            public MinMaxCurve startSpeed { get; set; } = 5f;
            public MinMaxCurve startSize { get; set; } = 1f;
            public Color startColorValue { get; set; } = Color.white;
            public float simulationSpeed { get; set; } = 1f;
            public bool playOnAwake { get; set; } = true;
            public MinMaxCurve gravityModifier { get; set; } = 0f;
            public int maxParticles { get; set; } = 1000;
        }
        public class EmissionModule
        {
            public bool enabled { get; set; } = true;
            public MinMaxCurve rateOverTime { get; set; } = 10f;
            public MinMaxCurve rateOverDistance { get; set; } = 0f;
        }
    }

    public enum ParticleSystemStopBehavior { StopEmittingAndClear, StopEmitting }

    // Draws the polyline as camera-facing quads (Unity's default alignment "View") in an ImmediateMesh under the object.
    public partial class LineRenderer : Renderer
    {
        readonly List<Vector3> points = new List<Vector3>();
        Godot.MeshInstance3D drawer;
        Godot.ImmediateMesh mesh;
        bool hooked;
        float startW = 1f, endW = 1f, mult = 1f;
        Color startC = Color.white, endC = Color.white;
        bool isLoop, worldSpace = true;

        public int positionCount { get => points.Count; set { while (points.Count < value) points.Add(Vector3.zero); while (points.Count > value) points.RemoveAt(points.Count - 1); Touch(); } }
        public void SetPosition(int index, Vector3 position) { if (index >= 0 && index < points.Count) { points[index] = position; Touch(); } }
        public Vector3 GetPosition(int index) => index >= 0 && index < points.Count ? points[index] : Vector3.zero;
        public void SetPositions(Vector3[] positions) { points.Clear(); points.AddRange(positions); Touch(); }
        public int GetPositions(Vector3[] positions) { int n = Math.Min(positions.Length, points.Count); for (int i = 0; i < n; i++) positions[i] = points[i]; return n; }
        public float startWidth { get => startW; set { startW = value; Touch(); } }
        public float endWidth { get => endW; set { endW = value; Touch(); } }
        public float widthMultiplier { get => mult; set { mult = value; Touch(); } }
        public bool loop { get => isLoop; set { isLoop = value; Touch(); } }
        public bool useWorldSpace { get => worldSpace; set { worldSpace = value; Touch(); } }
        public Color startColor { get => startC; set { startC = value; Touch(); } }
        public Color endColor { get => endC; set { endC = value; Touch(); } }
        public int numCornerVertices { get; set; }
        public int numCapVertices { get; set; }
        public void Simplify(float tolerance) { }

        void Touch()
        {
            if (gameObject == null || gameObject.node == null) return;
            if (drawer == null || !Godot.GodotObject.IsInstanceValid(drawer))
            {
                mesh = new Godot.ImmediateMesh();
                drawer = new Godot.MeshInstance3D
                {
                    Name = "LineRendererMesh",
                    Mesh = mesh,
                    CastShadow = Godot.GeometryInstance3D.ShadowCastingSetting.Off,
                    MaterialOverride = new Godot.StandardMaterial3D
                    {
                        ShadingMode = Godot.BaseMaterial3D.ShadingModeEnum.Unshaded,
                        VertexColorUseAsAlbedo = true,
                        CullMode = Godot.BaseMaterial3D.CullModeEnum.Disabled,
                        Transparency = Godot.BaseMaterial3D.TransparencyEnum.Alpha,
                    },
                };
                gameObject.node.AddChild(drawer);
            }
            if (!hooked) { hooked = true; Godot.RenderingServer.Singleton.FramePreDraw += Rebuild; }
            Rebuild();
        }

        void Rebuild()
        {
            if (drawer == null || !Godot.GodotObject.IsInstanceValid(drawer)) { if (hooked) { Godot.RenderingServer.Singleton.FramePreDraw -= Rebuild; hooked = false; } return; }
            mesh.ClearSurfaces();
            int n = points.Count;
            if (n < 2 || !drawer.IsInsideTree()) return;
            var cam = drawer.GetViewport()?.GetCamera3D();
            var camPos = cam != null ? cam.GlobalPosition : new Godot.Vector3(0, 0, 10);
            var toWorld = gameObject.node as Godot.Node3D;
            // Points in Godot world space.
            var w = new Godot.Vector3[n];
            for (int i = 0; i < n; i++)
                w[i] = worldSpace ? UnityConvert.ToGodot(points[i]) : (toWorld != null ? toWorld.GlobalTransform * UnityConvert.ToGodot(points[i]) : UnityConvert.ToGodot(points[i]));
            // The mesh lives under the object, so vertices are given in the drawer's local space.
            var inv = drawer.GlobalTransform.AffineInverse();
            int segs = isLoop ? n : n - 1;
            var verts = new List<(Godot.Vector3, Godot.Color)>();
            for (int i = 0; i < segs; i++)
            {
                int j = (i + 1) % n;
                var a = w[i]; var b = w[j];
                float ta = n > 1 ? (float)i / (n - 1) : 0f, tb = n > 1 ? (float)(i + 1) / (n - 1) : 1f;
                float wa = Mathf.Lerp(startW, endW, ta) * mult * 0.5f, wb = Mathf.Lerp(startW, endW, tb) * mult * 0.5f;
                var dir = (b - a);
                if (dir.LengthSquared() < 1e-12f) continue;
                var side = dir.Cross(camPos - (a + b) * 0.5f);
                if (side.LengthSquared() < 1e-12f) side = dir.Cross(Godot.Vector3.Up);
                if (side.LengthSquared() < 1e-12f) side = dir.Cross(Godot.Vector3.Right);
                side = side.Normalized();
                Godot.Color ca = Lerp(startC, endC, ta), cb = Lerp(startC, endC, tb);
                var a1 = inv * (a + side * wa); var a2 = inv * (a - side * wa);
                var b1 = inv * (b + side * wb); var b2 = inv * (b - side * wb);
                void V(Godot.Vector3 p, Godot.Color c) => verts.Add((p, c));
                V(a1, ca); V(a2, ca); V(b1, cb);
                V(b1, cb); V(a2, ca); V(b2, cb);
            }
            if (verts.Count == 0) return;
            mesh.SurfaceBegin(Godot.Mesh.PrimitiveType.Triangles);
            foreach (var (p, c) in verts) { mesh.SurfaceSetColor(c); mesh.SurfaceAddVertex(p); }
            mesh.SurfaceEnd();
        }

        static Godot.Color Lerp(Color a, Color b, float t) => new Godot.Color(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
    }

    [Serializable] public struct JointMotor2D { public float motorSpeed; public float maxMotorTorque; }
    [Serializable] public struct JointAngleLimits2D { public float min; public float max; }
    [Serializable] public struct JointTranslationLimits2D { public float min; public float max; }

    // The importer turns Unity's 2D joints into PinJoint2D, DampedSpringJoint2D and GrooveJoint2D children of the
    // object's body, named like the Unity component. The properties below read and write those nodes.
    public abstract class Joint2D : Behaviour
    {
        internal static Godot.Node FindJoint(GameObject go, string typeName)
        {
            foreach (var c in go.node.GetChildren()) if (c.Name == typeName) return c;
            return null;
        }
        internal static void RegisterJoint(Type t, Func<Component> make) =>
            GameObject.RegisterBuiltin(t, go => FindJoint(go, t.Name) != null ? make() : null);

        protected Godot.Node J => FindJoint(gameObject, GetType().Name);
        // Unity's connected body sits on node B (or A for a slider, where Godot's groove belongs to the other body).
        string connectedSlot => this is SliderJoint2D ? "node_a" : "node_b";

        public Rigidbody2D connectedBody
        {
            get
            {
                var j = J;
                if (j == null) return null;
                var path = (Godot.NodePath)j.Get(connectedSlot);
                if (path.IsEmpty) return null;
                var n = j.GetNodeOrNull(path);
                return n == null ? null : GameObject.FromNode(n)?.GetComponent<Rigidbody2D>();
            }
            set
            {
                var j = J;
                if (j == null) return;
                j.Set(connectedSlot, value == null ? new Godot.NodePath() : j.GetPathTo(value.gameObject.node));
            }
        }
        public bool enableCollision
        {
            get => J != null && !(bool)J.Get("exclude_nodes_from_collision");
            set => J?.Set("exclude_nodes_from_collision", !value);
        }
        public float breakForce { get; set; } = float.PositiveInfinity;
        public float breakTorque { get; set; } = float.PositiveInfinity;
        public Vector2 anchor
        {
            get => J == null ? Vector2.zero : UnityConvert.ToUnity2(((Godot.Node2D)J).Position);
            set { if (J is Godot.Node2D n) n.Position = UnityConvert.ToGodot2(value); }
        }
        public Vector2 connectedAnchor { get; set; }
        public bool autoConfigureConnectedAnchor { get; set; } = true;
        public Rigidbody2D attachedRigidbody => gameObject.GetComponent<Rigidbody2D>();
    }

    public class HingeJoint2D : Joint2D
    {
        [System.Runtime.CompilerServices.ModuleInitializer] internal static void Register() => RegisterJoint(typeof(HingeJoint2D), () => new HingeJoint2D());
        public bool useMotor { get => J != null && (bool)J.Get("motor_enabled"); set => J?.Set("motor_enabled", value); }
        public bool useLimits { get => J != null && (bool)J.Get("angular_limit_enabled"); set => J?.Set("angular_limit_enabled", value); }
        public JointMotor2D motor
        {
            get => new JointMotor2D { motorSpeed = J == null ? 0f : UnityConvert.ToUnityDegrees((float)J.Get("motor_target_velocity")), maxMotorTorque = 10000f };
            set => J?.Set("motor_target_velocity", UnityConvert.ToGodotRadians(value.motorSpeed));
        }
        public JointAngleLimits2D limits
        {
            // Godot's y axis points down: the limits swap and change sign.
            get => J == null ? default : new JointAngleLimits2D { min = UnityConvert.ToUnityDegrees((float)J.Get("angular_limit_upper")), max = UnityConvert.ToUnityDegrees((float)J.Get("angular_limit_lower")) };
            set { J?.Set("angular_limit_lower", UnityConvert.ToGodotRadians(value.max)); J?.Set("angular_limit_upper", UnityConvert.ToGodotRadians(value.min)); }
        }
        // Angle between the two bodies in degrees, counter-clockwise positive (zero at the start).
        public float jointAngle
        {
            get
            {
                var a = attachedRigidbody; var b = connectedBody;
                return a == null ? 0f : a.rotation - (b != null ? b.rotation : 0f) - referenceAngle;
            }
        }
        float referenceAngle => 0f;
        public float jointSpeed
        {
            get { var a = attachedRigidbody; var b = connectedBody; return a == null ? 0f : a.angularVelocity - (b != null ? b.angularVelocity : 0f); }
        }
    }

    // Godot's damped spring takes stiffness and a damping coefficient; Unity gives frequency and damping ratio.
    public abstract class SpringLikeJoint2D : Joint2D
    {
        float freq = 1f, ratio;
        float EffectiveMass()
        {
            var a = attachedRigidbody; var b = connectedBody;
            float ma = a != null ? a.mass : 1f;
            return b != null ? ma * b.mass / (ma + b.mass) : ma;
        }
        void Apply()
        {
            if (J == null) return;
            float m = EffectiveMass(), w = (float)(System.Math.PI * 2) * (freq > 0f ? freq : 6f);
            J.Set("stiffness", m * w * w);
            J.Set("damping", 2f * ratio * m * w);
        }
        public float frequency { get => freq; set { freq = value; Apply(); } }
        public float dampingRatio { get => ratio; set { ratio = value; Apply(); } }
        public float distance
        {
            get => J == null ? 0f : (float)J.Get("rest_length") / UnityConvert.PixelsPerUnit;
            set => J?.Set("rest_length", value * UnityConvert.PixelsPerUnit);
        }
        public bool autoConfigureDistance { get; set; }
    }
    public class SpringJoint2D : SpringLikeJoint2D
    {
        [System.Runtime.CompilerServices.ModuleInitializer] internal static void Register() => RegisterJoint(typeof(SpringJoint2D), () => new SpringJoint2D());
    }
    public class DistanceJoint2D : SpringLikeJoint2D
    {
        [System.Runtime.CompilerServices.ModuleInitializer] internal static void Register() => RegisterJoint(typeof(DistanceJoint2D), () => new DistanceJoint2D());
        public bool maxDistanceOnly { get; set; }
    }
    public class FixedJoint2D : Joint2D
    {
        [System.Runtime.CompilerServices.ModuleInitializer] internal static void Register() => RegisterJoint(typeof(FixedJoint2D), () => new FixedJoint2D());
        public float frequency { get; set; }
        public float dampingRatio { get; set; }
    }
    public class SliderJoint2D : Joint2D
    {
        [System.Runtime.CompilerServices.ModuleInitializer] internal static void Register() => RegisterJoint(typeof(SliderJoint2D), () => new SliderJoint2D());
        public bool useLimits { get; set; } = true;
        public bool useMotor { get; set; }
        public float angle => J is Godot.Node2D n ? UnityConvert.ToUnityDegrees(n.GlobalRotation + (float)(System.Math.PI / 2)) : 0f;
        public JointTranslationLimits2D limits
        {
            get
            {
                if (J == null) return default;
                float off = (float)J.Get("initial_offset"), len = (float)J.Get("length");
                return new JointTranslationLimits2D { min = -off / UnityConvert.PixelsPerUnit, max = (len - off) / UnityConvert.PixelsPerUnit };
            }
        }
        // Distance of the sliding body's anchor from its start position, in units.
        public float jointTranslation => 0f;
    }
    public class WheelJoint2D : Joint2D { public bool useMotor { get; set; } }
}

namespace UnityEngine.InputSystem
{
    public enum InputActionPhase { Disabled, Waiting, Started, Performed, Canceled }

    // Reads the Godot input action of the same name (the importer maps Unity input actions to the InputMap).
    public class InputAction
    {
        public string name { get; }
        public InputAction(string name = null, InputActionType type = InputActionType.Value, string binding = null) { this.name = name ?? ""; }
        public struct CallbackContext
        {
            internal InputAction action;
            public InputActionPhase phase { get; internal set; }
            public InputAction.CallbackContext Self => this;
            public T ReadValue<T>() where T : struct => action.ReadValue<T>();
            public bool ReadValueAsButton() => action.IsPressed();
            public bool performed => phase == InputActionPhase.Performed;
            public bool started => phase == InputActionPhase.Started;
            public bool canceled => phase == InputActionPhase.Canceled;
        }
        public event Action<CallbackContext> started, performed, canceled;
        public bool enabled { get; private set; }
        public void Enable() { enabled = true; }
        public void Disable() { enabled = false; }
        bool Has => name.Length > 0 && Godot.InputMap.HasAction(name);
        public bool IsPressed() => enabled && Has && Godot.Input.IsActionPressed(name);
        public bool WasPressedThisFrame() => enabled && Has && Godot.Input.IsActionJustPressed(name);
        public bool WasReleasedThisFrame() => enabled && Has && Godot.Input.IsActionJustReleased(name);
        public bool triggered => WasPressedThisFrame();
        public T ReadValue<T>() where T : struct
        {
            if (!enabled || !Has) return default;
            object v;
            if (typeof(T) == typeof(float)) v = Godot.Input.GetActionStrength(name);
            else if (typeof(T) == typeof(bool)) v = Godot.Input.IsActionPressed(name);
            else if (typeof(T) == typeof(Vector2))
            {
                // A 2D action reads the four directional actions "<name>_left/_right/_up/_down" when they exist.
                bool four = Godot.InputMap.HasAction(name + "_left");
                var g = four ? Godot.Input.GetVector(name + "_left", name + "_right", name + "_down", name + "_up") : Godot.Vector2.Zero;
                v = new Vector2(g.X, g.Y);
            }
            else v = default(T);
            return (T)v;
        }
    }
    public enum InputActionType { Value, Button, PassThrough }

    public class InputActionReference { public InputAction action { get; set; } public static implicit operator InputAction(InputActionReference r) => r?.action; }

    public class InputActionMap
    {
        public string name { get; set; }
        readonly Dictionary<string, InputAction> actions = new Dictionary<string, InputAction>();
        public InputAction FindAction(string actionName, bool throwIfNotFound = false) { if (!actions.TryGetValue(actionName, out var a)) actions[actionName] = a = new InputAction(actionName); return a; }
        public InputAction this[string actionName] => FindAction(actionName);
        public void Enable() { foreach (var a in actions.Values) a.Enable(); }
        public void Disable() { foreach (var a in actions.Values) a.Disable(); }
    }

    public class InputActionAsset : ScriptableObject
    {
        readonly Dictionary<string, InputActionMap> maps = new Dictionary<string, InputActionMap>();
        public InputActionMap FindActionMap(string mapName, bool throwIfNotFound = false) { if (!maps.TryGetValue(mapName, out var m)) maps[mapName] = m = new InputActionMap { name = mapName }; return m; }
        public InputAction FindAction(string actionName, bool throwIfNotFound = false) => FindActionMap("").FindAction(actionName);
        public void Enable() { foreach (var m in maps.Values) m.Enable(); }
        public void Disable() { foreach (var m in maps.Values) m.Disable(); }
    }

    public struct InputBinding { public string path; public string action; }
}
