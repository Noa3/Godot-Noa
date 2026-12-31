using System;
using System.Collections.Generic;

namespace UnityEngine
{
    public enum ForceMode { Force, Impulse, VelocityChange, Acceleration }
    public enum RigidbodyInterpolation { None, Interpolate, Extrapolate }
    public enum CollisionDetectionMode { Discrete, Continuous, ContinuousDynamic, ContinuousSpeculative }
    public enum LocalPhysicsMode { None = 0, Physics2D = 1, Physics3D = 2 }
    [Flags]
    public enum RigidbodyConstraints
    {
        None = 0, FreezePositionX = 2, FreezePositionY = 4, FreezePositionZ = 8, FreezeRotationX = 16, FreezeRotationY = 32, FreezeRotationZ = 64,
        FreezePosition = 14, FreezeRotation = 112, FreezeAll = 126,
    }

    // Built-in components are thin wrappers over the Godot node of their GameObject (created on first GetComponent).
    public class Rigidbody : Component
    {
        Godot.RigidBody3D body => gameObject.node as Godot.RigidBody3D;
        public Vector3 velocity { get => UnityConvert.ToUnity(Godot.PhysicsServer3D.BodyGetState(body.GetRid(), Godot.PhysicsServer3D.BodyState.LinearVelocity).AsVector3()); set => body.LinearVelocity = UnityConvert.ToGodot(value); }
        public Vector3 angularVelocity { get => UnityConvert.ToUnity(Godot.PhysicsServer3D.BodyGetState(body.GetRid(), Godot.PhysicsServer3D.BodyState.AngularVelocity).AsVector3()); set => body.AngularVelocity = UnityConvert.ToGodot(value); }
        public float mass { get => body.Mass; set => body.Mass = value; }
        public float drag { get => body.LinearDamp; set => body.LinearDamp = value; }
        public float angularDrag { get => body.AngularDamp; set => body.AngularDamp = value; }
        public bool useGravity { get => body.GravityScale != 0f; set => body.GravityScale = value ? 1f : 0f; }
        public bool isKinematic
        {
            get => body.Freeze && body.FreezeMode == Godot.RigidBody3D.FreezeModeEnum.Kinematic;
            set { body.FreezeMode = Godot.RigidBody3D.FreezeModeEnum.Kinematic; body.Freeze = value; }
        }
        public Vector3 linearVelocity { get => velocity; set => velocity = value; }
        public float linearDamping { get => drag; set => drag = value; }
        public float angularDamping { get => angularDrag; set => angularDrag = value; }
        public bool detectCollisions { get; set; } = true;
        public RigidbodyInterpolation interpolation { get; set; }
        public CollisionDetectionMode collisionDetectionMode
        {
            get => body.ContinuousCd ? CollisionDetectionMode.Continuous : CollisionDetectionMode.Discrete;
            set => body.ContinuousCd = value != CollisionDetectionMode.Discrete;
        }
        RigidbodyConstraints constraintsState;
        public RigidbodyConstraints constraints
        {
            get => constraintsState;
            set
            {
                constraintsState = value;
                body.AxisLockLinearX = (value & RigidbodyConstraints.FreezePositionX) != 0;
                body.AxisLockLinearY = (value & RigidbodyConstraints.FreezePositionY) != 0;
                body.AxisLockLinearZ = (value & RigidbodyConstraints.FreezePositionZ) != 0;
                body.AxisLockAngularX = (value & RigidbodyConstraints.FreezeRotationX) != 0;
                body.AxisLockAngularY = (value & RigidbodyConstraints.FreezeRotationY) != 0;
                body.AxisLockAngularZ = (value & RigidbodyConstraints.FreezeRotationZ) != 0;
            }
        }
        public Vector3 centerOfMass
        {
            get => UnityConvert.ToUnity(body.CenterOfMass);
            set { body.CenterOfMassMode = Godot.RigidBody3D.CenterOfMassModeEnum.Custom; body.CenterOfMass = UnityConvert.ToGodot(value); }
        }
        public Vector3 worldCenterOfMass => UnityConvert.ToUnity(body.GlobalTransform * body.CenterOfMass);
        public void ResetCenterOfMass() => body.CenterOfMassMode = Godot.RigidBody3D.CenterOfMassModeEnum.Auto;
        public float maxAngularVelocity { get; set; } = 7f;
        public float maxDepenetrationVelocity { get; set; } = 10f;
        public float sleepThreshold { get; set; } = 0.005f;
        public int solverIterations { get; set; } = 6;
        public int solverVelocityIterations { get; set; } = 1;
        public bool IsSleeping() => body.Sleeping;
        public void Sleep() => body.Sleeping = true;
        public void WakeUp() => body.Sleeping = false;
        public void AddForceAtPosition(Vector3 force, Vector3 position, ForceMode mode = ForceMode.Force)
        {
            var f = UnityConvert.ToGodot(force);
            var offset = UnityConvert.ToGodot(position) - body.GlobalPosition;
            if (mode == ForceMode.Impulse || mode == ForceMode.VelocityChange) body.ApplyImpulse(f, offset); else body.ApplyForce(f, offset);
        }
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius, float upwardsModifier = 0f, ForceMode mode = ForceMode.Force)
        {
            var dir = position - explosionPosition;
            float dist = dir.magnitude;
            if (explosionRadius > 0f && dist > explosionRadius) return;
            dir = dist > 1e-5f ? dir / dist : Vector3.up;
            if (upwardsModifier != 0f) dir = (dir + Vector3.up * upwardsModifier).normalized;
            float falloff = explosionRadius > 0f ? 1f - dist / explosionRadius : 1f;
            AddForce(dir * explosionForce * falloff, mode);
        }
        public Vector3 position { get => transform.position; set => transform.position = value; }
        public Quaternion rotation { get => transform.rotation; set => transform.rotation = value; }
        public void MovePosition(Vector3 p) => transform.position = p;
        public void MoveRotation(Quaternion q) => transform.rotation = q;

        public void AddForce(Vector3 force, ForceMode mode = ForceMode.Force)
        {
            var f = UnityConvert.ToGodot(force);
            switch (mode)
            {
                case ForceMode.Force: body.ApplyCentralForce(f); break;
                case ForceMode.Impulse: body.ApplyCentralImpulse(f); break;
                case ForceMode.VelocityChange: body.ApplyCentralImpulse(f * body.Mass); break;
                case ForceMode.Acceleration: body.ApplyCentralForce(f * body.Mass); break;
            }
        }
        public void AddForce(float x, float y, float z, ForceMode mode = ForceMode.Force) => AddForce(new Vector3(x, y, z), mode);
        public void AddRelativeForce(Vector3 force, ForceMode mode = ForceMode.Force) => AddForce(transform.rotation * force, mode);
        public void AddTorque(Vector3 torque, ForceMode mode = ForceMode.Force)
        {
            // Mirroring Z turns a torque (pseudo vector) into (-x, -y, z).
            var t = new Godot.Vector3(-torque.x, -torque.y, torque.z);
            if (mode == ForceMode.Impulse) body.ApplyTorqueImpulse(t); else body.ApplyTorque(t);
        }
    }

    public class Collider : Component
    {
        Godot.CollisionShape3D shape
        {
            get
            {
                foreach (var c in gameObject.node.GetChildren()) if (c is Godot.CollisionShape3D s) return s;
                return null;
            }
        }
        public bool enabled { get => shape != null && !shape.Disabled; set { var s = shape; if (s != null) s.Disabled = !value; } }
        bool? triggerOverride;
        // A trigger is an Area3D in the imported scene; a script cannot turn a body into an area afterwards, so a change is only remembered.
        public bool isTrigger { get => triggerOverride ?? gameObject.node is Godot.Area3D; set => triggerOverride = value; }
        public Rigidbody attachedRigidbody => gameObject.GetComponent<Rigidbody>();
        internal Godot.CollisionShape3D Shape3D => shape;
        public bool contactOffsetUsed => false;
        public float contactOffset { get; set; } = 0.01f;
        public PhysicMaterial sharedMaterial { get; set; }
        public PhysicMaterial material { get => sharedMaterial; set => sharedMaterial = value; }

        // World-space box around the collider's shape.
        public Bounds bounds
        {
            get
            {
                var s = shape;
                if (s?.Shape == null) return new Bounds(transform.position, Vector3.zero);
                var mesh = s.Shape.GetDebugMesh();
                var box = mesh.GetAabb();
                var t = s.GlobalTransform;
                bool first = true; Vector3 min = Vector3.zero, max = Vector3.zero;
                for (int i = 0; i < 8; i++)
                {
                    var corner = box.Position + new Godot.Vector3((i & 1) != 0 ? box.Size.X : 0f, (i & 2) != 0 ? box.Size.Y : 0f, (i & 4) != 0 ? box.Size.Z : 0f);
                    var w = UnityConvert.ToUnity(t * corner);
                    if (first) { min = max = w; first = false; } else { min = Vector3.Min(min, w); max = Vector3.Max(max, w); }
                }
                var b = new Bounds(); b.SetMinMax(min, max); return b;
            }
        }
        public Vector3 ClosestPoint(Vector3 position)
        {
            var b = bounds;
            return new Vector3(Mathf.Clamp(position.x, b.min.x, b.max.x), Mathf.Clamp(position.y, b.min.y, b.max.y), Mathf.Clamp(position.z, b.min.z, b.max.z));
        }
    }
    public class PhysicMaterial : Object
    {
        public float dynamicFriction { get; set; } = 0.6f;
        public float staticFriction { get; set; } = 0.6f;
        public float bounciness { get; set; }
    }
    public class BoxCollider : Collider
    {
        Godot.BoxShape3D S => Shape3D?.Shape as Godot.BoxShape3D;
        public Vector3 size { get => S == null ? Vector3.zero : new Vector3(S.Size.X, S.Size.Y, S.Size.Z); set { if (S != null) S.Size = new Godot.Vector3(value.x, value.y, value.z); } }
        public Vector3 center { get => Shape3D == null ? Vector3.zero : UnityConvert.ToUnity(Shape3D.Position); set { if (Shape3D != null) Shape3D.Position = UnityConvert.ToGodot(value); } }
    }
    public class SphereCollider : Collider
    {
        Godot.SphereShape3D S => Shape3D?.Shape as Godot.SphereShape3D;
        public float radius { get => S?.Radius ?? 0f; set { if (S != null) S.Radius = value; } }
        public Vector3 center { get => Shape3D == null ? Vector3.zero : UnityConvert.ToUnity(Shape3D.Position); set { if (Shape3D != null) Shape3D.Position = UnityConvert.ToGodot(value); } }
    }
    public class CapsuleCollider : Collider
    {
        Godot.CapsuleShape3D S => Shape3D?.Shape as Godot.CapsuleShape3D;
        public float radius { get => S?.Radius ?? 0f; set { if (S != null) S.Radius = value; } }
        public float height { get => S?.Height ?? 0f; set { if (S != null) S.Height = value; } }
        // 0 = X, 1 = Y, 2 = Z axis.
        public int direction { get; set; } = 1;
        public Vector3 center { get => Shape3D == null ? Vector3.zero : UnityConvert.ToUnity(Shape3D.Position); set { if (Shape3D != null) Shape3D.Position = UnityConvert.ToGodot(value); } }
    }
    public class MeshCollider : Collider
    {
        public bool convex { get => Shape3D?.Shape is Godot.ConvexPolygonShape3D; set { } }
        public Mesh sharedMesh { get; set; }
        public Mesh mesh { get => sharedMesh; set => sharedMesh = value; }
    }

    public class Camera : Behaviour
    {
        // What the camera shows where it sees nothing. Drives Camera3D/Camera2D.background_mode and background_color of the node behind
        // this camera. Depth only and Nothing cannot be drawn over another base camera here (one camera is current per view), so they
        // leave the node as it is; the flag is still kept for scripts that read it.
        CameraClearFlags? clearFlagsSet;
        public CameraClearFlags clearFlags
        {
            get => clearFlagsSet ?? (Info.ContainsKey("clear_flags") ? (CameraClearFlags)Info["clear_flags"].AsInt32() : CameraClearFlags.Skybox);
            set { clearFlagsSet = value; ApplyBackground(); }
        }
        Color? backgroundColorSet;
        Color ImportedBackground()
        {
            if (!Info.ContainsKey("background")) return new Color(0.19f, 0.30f, 0.47f, 1f);
            var b = Info["background"].AsColor();
            return new Color(b.R, b.G, b.B, b.A);
        }
        void ApplyBackground()
        {
            if (gameObject == null || gameObject.node == null) return;
            var flags = clearFlags;
            var c = backgroundColorSet ?? ImportedBackground();
            var gc = new Godot.Color(c.r, c.g, c.b, c.a);
            if (cam != null)
            {
                cam.BackgroundColor = gc;
                if (flags == CameraClearFlags.Skybox) cam.BackgroundMode = Godot.Camera3D.BackgroundModeEnum.Sky;
                else if (flags == CameraClearFlags.SolidColor) cam.BackgroundMode = Godot.Camera3D.BackgroundModeEnum.Color;
            }
            else if (cam2 != null)
            {
                cam2.BackgroundColor = gc;
                if (flags == CameraClearFlags.Skybox || flags == CameraClearFlags.SolidColor) cam2.BackgroundMode = Godot.Camera2D.BackgroundModeEnum.Color;
            }
        }
        public bool allowHDR { get; set; } = true;
        public bool allowMSAA { get; set; } = true;
        public bool allowDynamicResolution { get; set; }
        Godot.Camera3D cam
        {
            get
            {
                if (gameObject.node is Godot.Camera3D c) return c;
                foreach (var ch in gameObject.node.GetChildren()) if (ch is Godot.Camera3D cc) return cc;
                return null;
            }
        }
        // A 2D scene's camera (the converter makes a Camera2D of a Unity camera there).
        Godot.Camera2D cam2
        {
            get
            {
                if (gameObject.node is Godot.Camera2D c) return c;
                foreach (var ch in gameObject.node.GetChildren()) if (ch is Godot.Camera2D cc) return cc;
                return null;
            }
        }
        bool is2D => cam == null && cam2 != null;
        const float Ppu = UnityConvert.PixelsPerUnit;
        Godot.Vector2 ViewSize => cam2.GetViewport().GetVisibleRect().Size;
        static Color clearColor = new Color(0.19f, 0.30f, 0.47f, 0f);
        public Color backgroundColor
        {
            get
            {
                if (backgroundColorSet.HasValue) return backgroundColorSet.Value;
                if (cam != null) { var b = cam.BackgroundColor; return new Color(b.R, b.G, b.B, b.A); }
                if (cam2 != null) { var b = cam2.BackgroundColor; return new Color(b.R, b.G, b.B, b.A); }
                var c = Godot.RenderingServer.GetDefaultClearColor(); return new Color(c.R, c.G, c.B, c.A);
            }
            set
            {
                backgroundColorSet = value; clearColor = value;
                // A camera node of its own: the colour belongs to this camera. A detached one has no view, so the project's clear colour is what scripts always changed.
                if (cam != null || cam2 != null) ApplyBackground();
                else Godot.RenderingServer.SetDefaultClearColor(new Godot.Color(value.r, value.g, value.b, value.a));
            }
        }
        public static Camera current => main;
        public int pixelWidth => is2D ? (int)ViewSize.X : (int)(UnityRuntime.Tree?.Root.Size.X ?? 0);
        public int pixelHeight => is2D ? (int)ViewSize.Y : (int)(UnityRuntime.Tree?.Root.Size.Y ?? 0);
        public Rect pixelRect => new Rect(0, 0, pixelWidth, pixelHeight);
        public Vector3 ScreenToViewportPoint(Vector3 s) => new Vector3(s.x / Math.Max(1, pixelWidth), s.y / Math.Max(1, pixelHeight), s.z);
        public Vector3 ViewportToScreenPoint(Vector3 v) => new Vector3(v.x * pixelWidth, v.y * pixelHeight, v.z);
        public Vector3 ViewportToWorldPoint(Vector3 v) => ScreenToWorldPoint(ViewportToScreenPoint(v));
        public Vector3 WorldToViewportPoint(Vector3 w) => ScreenToViewportPoint(WorldToScreenPoint(w));

        // 2D: the screen is y up like Unity's; the view centre is where the Godot camera looks, zoom and rotation as set.
        Vector3 Screen2DToWorld(Vector3 screen)
        {
            var c = cam2; var size = ViewSize;
            var offset = (new Godot.Vector2(screen.x, size.Y - screen.y) - size / 2f) / c.Zoom;
            if (!c.IgnoreRotation) offset = offset.Rotated(c.GlobalRotation);
            var w = UnityConvert.ToUnity2D3(c.GetScreenCenterPosition() + offset);
            w.z = transform.position.z + screen.z;
            return w;
        }
        Vector3 World2DToScreen(Vector3 world)
        {
            var c = cam2; var size = ViewSize;
            var offset = UnityConvert.ToGodot2(new Vector2(world.x, world.y)) - c.GetScreenCenterPosition();
            if (!c.IgnoreRotation) offset = offset.Rotated(-c.GlobalRotation);
            var s = offset * c.Zoom + size / 2f;
            return new Vector3(s.X, size.Y - s.Y, world.z - transform.position.z);
        }

        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(Camera), go =>
        {
            if (go.node is Godot.Camera2D || System.Linq.Enumerable.Any(System.Linq.Enumerable.OfType<Godot.Camera2D>(go.node.GetChildren()))) return new Camera();
            // A camera that is not the view of the scene (an overlay camera, one that renders into a texture): the import keeps its
            // data on the node, scripts still find the component and read its settings.
            if (!go.node.HasMeta("unity_camera")) return null;
            var info = go.node.GetMeta("unity_camera").AsGodotDictionary();
            var cam = new Camera();
            if (info.ContainsKey("clear_flags")) cam.clearFlags = (CameraClearFlags)info["clear_flags"].AsInt32();
            return cam;
        });

        // Not backed by a Godot camera: only the recorded settings exist.
        bool Detached => cam == null && cam2 == null;
        Godot.Collections.Dictionary Info => gameObject.node.HasMeta("unity_camera") ? gameObject.node.GetMeta("unity_camera").AsGodotDictionary() : new Godot.Collections.Dictionary();

        public static Camera main
        {
            get
            {
                var c2 = UnityRuntime.Tree?.Root.GetViewport().GetCamera2D();
                if (c2 != null && UnityRuntime.Tree.Root.GetViewport().GetCamera3D() == null)
                {
                    var g2 = GameObject.FromNode(c2.HasMeta("unity_go") ? c2 : c2.GetParent());
                    return g2?.GetComponent<Camera>();
                }
                var c = UnityRuntime.Tree?.Root.GetViewport().GetCamera3D();
                if (c == null) return null;
                var go = GameObject.FromNode(c.GetParent() is Godot.Node3D p && c.Name != "Camera" ? c : (c.GetParent() as Godot.Node3D ?? c));
                return go.GetComponent<Camera>();
            }
        }
        RenderTexture target;
        Godot.SubViewport targetView;
        // Drawing into a texture: the camera node stays where it is but is no longer the view of the window; a copy of it inside a SubViewport (that
        // follows it) draws the picture that RawImages and materials showing the texture receive.
        public RenderTexture targetTexture
        {
            get => target;
            set
            {
                if (value == target) return;
                target = value;
                if (cam == null) return;
                if (targetView != null && Godot.GodotObject.IsInstanceValid(targetView)) { targetView.QueueFree(); targetView = null; cam.Current = true; }
                if (value == null) return;
                targetView = new Godot.SubViewport { Name = "RenderTexture", Size = new Godot.Vector2I(System.Math.Max(1, value.width), System.Math.Max(1, value.height)), TransparentBg = true, RenderTargetUpdateMode = Godot.SubViewport.UpdateMode.Always };
                var inner = (Godot.Camera3D)cam.Duplicate();
                inner.Name = "Camera";
                targetView.AddChild(inner);
                cam.AddChild(targetView);
                inner.Current = true;
                var link = new Godot.RemoteTransform3D { Name = "CameraLink", RemotePath = new Godot.NodePath("../RenderTexture/Camera") };
                cam.AddChild(link);
                cam.Current = false;
                value.Attach(targetView);
            }
        }
        public Rect rect { get; set; } = new Rect(0, 0, 1, 1);
        public float depth { get => gameObject.node.GetMeta("unity_depth", 0f).AsSingle(); set => gameObject.node.SetMeta("unity_depth", value); }
        int detachedMask = int.MinValue;
        // 3D: the camera's cull mask. 2D and detached cameras: what a script set, else the mask the importer kept in meta unity_camera.
        public int cullingMask
        {
            get => cam != null ? (int)cam.CullMask : (detachedMask != int.MinValue ? detachedMask : Info.ContainsKey("culling_mask") ? unchecked((int)Info["culling_mask"].AsInt64()) : -1);
            set { if (cam != null) cam.CullMask = (uint)value; else detachedMask = value; }
        }
        // The engine camera node this component stands for (a Camera3D or a Camera2D), for the camera stack.
        internal Godot.Node GodotNode => (Godot.Node)cam ?? cam2;
        public float aspect { get; set; } = 16f / 9f;
        public void Render() { }
        public float fieldOfView { get => cam?.Fov ?? (Info.ContainsKey("fov") ? Info["fov"].AsSingle() : 60f); set { if (cam != null) cam.Fov = value; } }
        public float nearClipPlane { get => cam?.Near ?? 0.3f; set { if (cam != null) cam.Near = value; } }
        public float farClipPlane { get => cam?.Far ?? 1000f; set { if (cam != null) cam.Far = value; } }
        public bool orthographic
        {
            get => Detached ? Info.ContainsKey("orthographic") && Info["orthographic"].AsBool() : is2D || cam.Projection == Godot.Camera3D.ProjectionType.Orthogonal;
            set { if (cam != null) cam.Projection = value ? Godot.Camera3D.ProjectionType.Orthogonal : Godot.Camera3D.ProjectionType.Perspective; }
        }
        // 2D: half of the visible height in Unity units (zoom 1 shows height / 100 units).
        public float orthographicSize
        {
            get => Detached ? (Info.ContainsKey("ortho_size") ? Info["ortho_size"].AsSingle() : 5f) : is2D ? ViewSize.Y / (2f * cam2.Zoom.Y * Ppu) : cam.Size * 0.5f;
            set { if (Detached) { var d = Info; d["ortho_size"] = value; gameObject.node.SetMeta("unity_camera", d); } else if (is2D) { float z = ViewSize.Y / (2f * Math.Max(0.0001f, value) * Ppu); cam2.Zoom = new Godot.Vector2(z, z); } else cam.Size = value * 2f; }
        }
        public Vector3 ScreenToWorldPoint(Vector3 screen)
        {
            if (Detached) return main != null && main != this ? main.ScreenToWorldPoint(screen) : screen;
            if (is2D) return Screen2DToWorld(screen);
            var origin = cam.ProjectPosition(new Godot.Vector2(screen.x, screen.y), screen.z);
            return UnityConvert.ToUnity(origin);
        }
        public Vector3 WorldToScreenPoint(Vector3 world)
        {
            if (Detached) return main != null && main != this ? main.WorldToScreenPoint(world) : world;
            if (is2D) return World2DToScreen(world);
            var p = cam.UnprojectPosition(UnityConvert.ToGodot(world));
            float depth = -cam.ToLocal(UnityConvert.ToGodot(world)).Z;
            return new Vector3(p.X, p.Y, depth);
        }
        public Ray ScreenPointToRay(Vector3 screen)
        {
            if (Detached) return main != null && main != this ? main.ScreenPointToRay(screen) : new Ray(screen, new Vector3(0, 0, 1));
            if (is2D) return new Ray(Screen2DToWorld(screen), new Vector3(0, 0, 1));
            var from = cam.ProjectRayOrigin(new Godot.Vector2(screen.x, screen.y));
            var dir = cam.ProjectRayNormal(new Godot.Vector2(screen.x, screen.y));
            return new Ray(UnityConvert.ToUnity(from), UnityConvert.ToUnity(dir));
        }
    }

    public struct Ray
    {
        public Vector3 origin, direction;
        public Ray(Vector3 origin, Vector3 direction) { this.origin = origin; this.direction = direction.normalized; }
        public Vector3 GetPoint(float distance) => origin + direction * distance;
    }

    public struct RaycastHit
    {
        public Vector3 point, normal;
        public float distance;
        public Collider collider;
        public Transform transform => collider != null ? collider.transform : null;
        public Rigidbody rigidbody => collider != null ? collider.GetComponent<Rigidbody>() : null;
    }

    public static partial class Physics
    {
        public const int DefaultRaycastLayers = ~(1 << 2);
        public static int defaultSolverIterations { get; set; } = 6;
        public static int defaultSolverVelocityIterations { get; set; } = 1;
        public static bool reuseCollisionCallbacks { get; set; } = true;
        public static bool autoSimulation { get; set; } = true;
        public static bool queriesHitTriggers { get; set; } = true;
        public static float bounceThreshold { get; set; } = 2f;
        public static float defaultContactOffset { get; set; } = 0.01f;
        public static void SyncTransforms() { }
        public static void IgnoreLayerCollision(int layer1, int layer2, bool ignore = true) => UnityLayers.Ignore(layer1, layer2, ignore, false);
        public static bool GetIgnoreLayerCollision(int layer1, int layer2) => UnityLayers.GetIgnore(layer1, layer2, false);
        public static void IgnoreCollision(Collider a, Collider b, bool ignore = true) { }
        public static Vector3 gravity
        {
            get
            {
                float g = (float)Godot.ProjectSettings.GetSetting("physics/3d/default_gravity", 9.8f).AsDouble();
                return new Vector3(0, -g, 0);
            }
            set => Godot.ProjectSettings.SetSetting("physics/3d/default_gravity", -value.y);
        }

        static Godot.PhysicsDirectSpaceState3D Space => UnityRuntime.Tree.Root.World3D.DirectSpaceState;

        // Unity layer n -> Godot collision layer bit n (same numbering, bit n).
        public static bool Raycast(Vector3 origin, Vector3 direction, out RaycastHit hit, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers)
        {
            hit = default;
            direction = direction.normalized;
            float len = float.IsPositiveInfinity(maxDistance) ? 100000f : maxDistance;
            using var q = Godot.PhysicsRayQueryParameters3D.Create(UnityConvert.ToGodot(origin), UnityConvert.ToGodot(origin + direction * len), (uint)layerMask);
            var r = Space.IntersectRay(q);
            if (r.Count == 0) return false;
            var pos = UnityConvert.ToUnity((Godot.Vector3)r["position"]);
            hit.point = pos;
            hit.normal = UnityConvert.ToUnity((Godot.Vector3)r["normal"]);
            hit.distance = Vector3.Distance(origin, pos);
            hit.collider = ColliderOf((Godot.GodotObject)r["collider"]);
            return true;
        }
        public static bool Raycast(Vector3 origin, Vector3 direction, float maxDistance = float.PositiveInfinity) => Raycast(origin, direction, out _, maxDistance);
        public static bool Raycast(Vector3 origin, Vector3 direction, float maxDistance, int layerMask) => Raycast(origin, direction, out _, maxDistance, layerMask);
        public static bool Raycast(Ray ray, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers) => Raycast(ray.origin, ray.direction, out _, maxDistance, layerMask);
        public static bool Linecast(Vector3 start, Vector3 end, int layerMask = DefaultRaycastLayers) => Raycast(start, end - start, out _, Vector3.Distance(start, end), layerMask);
        public static bool Linecast(Vector3 start, Vector3 end, out RaycastHit hit, int layerMask = DefaultRaycastLayers) => Raycast(start, end - start, out hit, Vector3.Distance(start, end), layerMask);
        public static bool Raycast(Ray ray, out RaycastHit hit, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers) => Raycast(ray.origin, ray.direction, out hit, maxDistance, layerMask);

        public static int RaycastNonAlloc(Vector3 origin, Vector3 direction, RaycastHit[] results, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers)
        {
            int n = 0;
            var skip = new Godot.Collections.Array<Godot.Rid>();
            var dir = direction.normalized;
            float len = float.IsPositiveInfinity(maxDistance) ? 100000f : maxDistance;
            while (n < results.Length)
            {
                using var q = Godot.PhysicsRayQueryParameters3D.Create(UnityConvert.ToGodot(origin), UnityConvert.ToGodot(origin + dir * len), (uint)layerMask);
                q.Exclude = skip;
                var r = Space.IntersectRay(q);
                if (r.Count == 0) break;
                var pos = UnityConvert.ToUnity((Godot.Vector3)r["position"]);
                results[n++] = new RaycastHit { point = pos, normal = UnityConvert.ToUnity((Godot.Vector3)r["normal"]), distance = Vector3.Distance(origin, pos), collider = ColliderOf((Godot.GodotObject)r["collider"]) };
                skip.Add((Godot.Rid)r["rid"]);
            }
            return n;
        }
        public static int RaycastNonAlloc(Ray ray, RaycastHit[] results, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers) => RaycastNonAlloc(ray.origin, ray.direction, results, maxDistance, layerMask);
        public static RaycastHit[] RaycastAll(Vector3 origin, Vector3 direction, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers)
        {
            var buf = new RaycastHit[64];
            int n = RaycastNonAlloc(origin, direction, buf, maxDistance, layerMask);
            return System.Linq.Enumerable.ToArray(System.Linq.Enumerable.Take(buf, n));
        }
        public static RaycastHit[] RaycastAll(Ray ray, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers) => RaycastAll(ray.origin, ray.direction, maxDistance, layerMask);
        // Box casts are approximated by the centre ray (the box size is ignored).
        public static int BoxCastNonAlloc(Vector3 center, Vector3 halfExtents, Vector3 direction, RaycastHit[] results, Quaternion orientation, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers) => RaycastNonAlloc(center, direction, results, maxDistance, layerMask);
        public static int BoxCastNonAlloc(Vector3 center, Vector3 halfExtents, Vector3 direction, RaycastHit[] results) => RaycastNonAlloc(center, direction, results);
        public static int SphereCastNonAlloc(Vector3 origin, float radius, Vector3 direction, RaycastHit[] results, float maxDistance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers) => RaycastNonAlloc(origin, direction, results, maxDistance, layerMask);

        public static int OverlapSphereNonAlloc(Vector3 position, float radius, Collider[] results, int layerMask = DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal)
        {
            var found = OverlapSphere(position, radius, layerMask);
            int n = Math.Min(found.Length, results.Length);
            Array.Copy(found, results, n);
            return n;
        }
        public static Collider[] OverlapSphere(Vector3 position, float radius, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => OverlapSphere(position, radius, layerMask);
        public static Collider[] OverlapSphere(Vector3 position, float radius, int layerMask = DefaultRaycastLayers)
        {
            using var shape = new Godot.SphereShape3D { Radius = radius };
            using var q = new Godot.PhysicsShapeQueryParameters3D
            {
                Shape = shape,
                Transform = new Godot.Transform3D(Godot.Basis.Identity, UnityConvert.ToGodot(position)),
                CollisionMask = (uint)layerMask,
                CollideWithAreas = true,
            };
            var list = new List<Collider>();
            foreach (var d in Space.IntersectShape(q, 64))
            {
                var c = ColliderOf((Godot.GodotObject)d["collider"]);
                if (c != null) list.Add(c);
            }
            return list.ToArray();
        }

        static Collider ColliderOf(Godot.GodotObject o)
        {
            if (!(o is Godot.Node3D n)) return null;
            var go = GameObject.FromNode(n);
            return go.GetComponent<Collider>() ?? go.AddBuiltin<Collider>();
        }
    }
}
