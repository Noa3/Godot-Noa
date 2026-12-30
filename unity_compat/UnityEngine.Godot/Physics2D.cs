using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    public enum ForceMode2D { Force, Impulse }
    public enum RigidbodyType2D { Dynamic, Kinematic, Static }

    // Unity's 2D physics components over the imported Godot 2D nodes. Units and y-up are Unity's; the border to Godot
    // converts (100 pixels per unit, y down, clockwise rotation).
    public partial class Rigidbody2D : Component
    {
        Godot.RigidBody2D body => gameObject.node as Godot.RigidBody2D;
        // Read from the physics server: the node's cached velocity lags one step behind, which would cancel gravity
        // in the common script pattern rb.velocity = new Vector2(x, rb.velocity.y).
        public Vector2 velocity
        {
            get => UnityConvert.ToUnity2(Godot.PhysicsServer2D.BodyGetState(body.GetRid(), Godot.PhysicsServer2D.BodyState.LinearVelocity).AsVector2());
            set => body.LinearVelocity = UnityConvert.ToGodot2(value);
        }
        // Degrees per second, counter-clockwise positive.
        public float angularVelocity { get => UnityConvert.ToUnityDegrees((float)Godot.PhysicsServer2D.BodyGetState(body.GetRid(), Godot.PhysicsServer2D.BodyState.AngularVelocity).AsDouble()); set => body.AngularVelocity = UnityConvert.ToGodotRadians(value); }
        public float mass { get => body.Mass; set => body.Mass = value; }
        public float gravityScale { get => body.GravityScale; set => body.GravityScale = value; }
        public float drag { get => body.LinearDamp; set => body.LinearDamp = value; }
        public float angularDrag { get => body.AngularDamp; set => body.AngularDamp = value; }
        public bool freezeRotation { get => body.LockRotation; set => body.LockRotation = value; }
        public bool simulated { get => !body.Freeze || body.FreezeMode == Godot.RigidBody2D.FreezeModeEnum.Kinematic; set => body.SetPhysicsProcess(value); }
        public bool isKinematic
        {
            get => body.Freeze && body.FreezeMode == Godot.RigidBody2D.FreezeModeEnum.Kinematic;
            set { body.FreezeMode = Godot.RigidBody2D.FreezeModeEnum.Kinematic; body.Freeze = value; }
        }
        public RigidbodyType2D bodyType
        {
            get => isKinematic ? RigidbodyType2D.Kinematic : (body.Freeze ? RigidbodyType2D.Static : RigidbodyType2D.Dynamic);
            set
            {
                body.FreezeMode = value == RigidbodyType2D.Static ? Godot.RigidBody2D.FreezeModeEnum.Static : Godot.RigidBody2D.FreezeModeEnum.Kinematic;
                body.Freeze = value != RigidbodyType2D.Dynamic;
            }
        }
        public Vector2 position { get => UnityConvert.ToUnity2(body.GlobalPosition); set => body.GlobalPosition = UnityConvert.ToGodot2(value); }
        public float rotation { get => UnityConvert.ToUnityDegrees(body.GlobalRotation); set => body.GlobalRotation = UnityConvert.ToGodotRadians(value); }
        public void MovePosition(Vector2 p) => position = p;
        public void MoveRotation(float degrees) => rotation = degrees;

        public void AddForce(Vector2 force, ForceMode2D mode = ForceMode2D.Force)
        {
            var f = UnityConvert.ToGodot2(force);
            if (mode == ForceMode2D.Impulse) body.ApplyCentralImpulse(f); else body.ApplyCentralForce(f);
        }
        public void AddTorque(float torque, ForceMode2D mode = ForceMode2D.Force)
        {
            // Counter-clockwise positive in Unity; Godot's y-down rotation is clockwise positive.
            float t = -torque * UnityConvert.PixelsPerUnit * UnityConvert.PixelsPerUnit;
            if (mode == ForceMode2D.Impulse) body.ApplyTorqueImpulse(t); else body.ApplyTorque(t);
        }
    }

    public partial class Collider2D : Component
    {
        Godot.CollisionShape2D shape
        {
            get
            {
                foreach (var c in gameObject.node.GetChildren()) if (c is Godot.CollisionShape2D s) return s;
                return null;
            }
        }
        public virtual bool enabled { get => shape != null && !shape.Disabled; set { var s = shape; if (s != null) s.Disabled = !value; } }
        public Rigidbody2D attachedRigidbody => gameObject.GetComponent<Rigidbody2D>();
    }
    public partial class BoxCollider2D : Collider2D { }
    public partial class CircleCollider2D : Collider2D { }

    [Serializable] public struct LayerMask
    {
        public int value;
        public static implicit operator int(LayerMask m) => m.value;
        static readonly string[] builtinLayers = { "Default", "TransparentFX", "Ignore Raycast", "", "Water", "UI" };
        // Layer names: the project's layer names (3D physics, then 2D physics), else Unity's built-in ones.
        public static string LayerToName(int layer)
        {
            if (layer < 0 || layer > 31) return "";
            foreach (var kind in new[] { "3d_physics", "2d_physics" })
            {
                string key = $"layer_names/{kind}/layer_{layer + 1}";
                if (Godot.ProjectSettings.HasSetting(key)) { var n = (string)Godot.ProjectSettings.GetSetting(key); if (!string.IsNullOrEmpty(n)) return n; }
            }
            return layer < builtinLayers.Length ? builtinLayers[layer] : "";
        }
        public static int NameToLayer(string name)
        {
            for (int i = 0; i < 32; i++) if (LayerToName(i) == name) return i;
            return -1;
        }
        public static int GetMask(params string[] layerNames)
        {
            int mask = 0;
            foreach (var n in layerNames) { int l = NameToLayer(n); if (l >= 0) mask |= 1 << l; }
            return mask;
        }
        public static implicit operator LayerMask(int v) => new LayerMask { value = v };
    }

    public struct RaycastHit2D
    {
        public Collider2D collider;
        public Vector2 point, normal;
        public float distance;
        public Transform transform => collider != null ? collider.transform : null;
        public Rigidbody2D rigidbody => collider != null ? collider.attachedRigidbody : null;
        public static implicit operator bool(RaycastHit2D h) => h.collider != null;
    }

    // Queries use Unity's units and y-up; layer n of Unity is bit n of Godot's collision layers.
    public static class Physics2D
    {
        public const int DefaultRaycastLayers = ~(1 << 2);
        public const int AllLayers = ~0;
        public static void IgnoreLayerCollision(int layer1, int layer2, bool ignore = true) => UnityLayers.Ignore(layer1, layer2, ignore, true);
        public static bool GetIgnoreLayerCollision(int layer1, int layer2) => UnityLayers.GetIgnore(layer1, layer2, true);
        public static Vector2 gravity
        {
            get
            {
                float g = (float)Godot.ProjectSettings.GetSetting("physics/2d/default_gravity", 980.0).AsDouble() / UnityConvert.PixelsPerUnit;
                return new Vector2(0f, -g);
            }
            set => Godot.ProjectSettings.SetSetting("physics/2d/default_gravity", -value.y * UnityConvert.PixelsPerUnit);
        }

        static Godot.PhysicsDirectSpaceState2D Space => UnityRuntime.Tree.Root.World2D.DirectSpaceState;

        static Collider2D ColliderOf(Godot.GodotObject o)
        {
            var go = o is Godot.Node n ? GameObject.OwnerOf(n) : null;
            if (go == null) return null;
            return go.GetComponent<Collider2D>() ?? go.AddBuiltin<Collider2D>();
        }

        public static RaycastHit2D Raycast(Vector2 origin, Vector2 direction, float distance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers)
        {
            var dir = direction.normalized;
            float len = float.IsPositiveInfinity(distance) ? 100000f : distance;
            using var q = Godot.PhysicsRayQueryParameters2D.Create(UnityConvert.ToGodot2(origin), UnityConvert.ToGodot2(origin + dir * len), (uint)layerMask);
            q.CollideWithAreas = false;
            var r = Space.IntersectRay(q);
            if (r.Count == 0) return default;
            var pos = UnityConvert.ToUnity2((Godot.Vector2)r["position"]);
            var n = (Godot.Vector2)r["normal"];
            return new RaycastHit2D { collider = ColliderOf((Godot.GodotObject)r["collider"]), point = pos, normal = new Vector2(n.X, -n.Y), distance = Vector2.Distance(origin, pos) };
        }

        public static int RaycastNonAlloc(Vector2 origin, Vector2 direction, RaycastHit2D[] results, float distance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers)
        {
            int n = 0;
            var skip = new Godot.Collections.Array<Godot.Rid>();
            var dir = direction.normalized;
            float len = float.IsPositiveInfinity(distance) ? 100000f : distance;
            while (n < results.Length)
            {
                using var q = Godot.PhysicsRayQueryParameters2D.Create(UnityConvert.ToGodot2(origin), UnityConvert.ToGodot2(origin + dir * len), (uint)layerMask);
                q.CollideWithAreas = false;
                q.Exclude = skip;
                var r = Space.IntersectRay(q);
                if (r.Count == 0) break;
                var pos = UnityConvert.ToUnity2((Godot.Vector2)r["position"]);
                var nm = (Godot.Vector2)r["normal"];
                results[n++] = new RaycastHit2D { collider = ColliderOf((Godot.GodotObject)r["collider"]), point = pos, normal = new Vector2(nm.X, -nm.Y), distance = Vector2.Distance(origin, pos) };
                skip.Add((Godot.Rid)r["rid"]);
            }
            return n;
        }
        public static RaycastHit2D[] RaycastAll(Vector2 origin, Vector2 direction, float distance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers)
        {
            var buf = new RaycastHit2D[64];
            return buf.Take(RaycastNonAlloc(origin, direction, buf, distance, layerMask)).ToArray();
        }
        public static int GetRayIntersectionNonAlloc(Ray ray, RaycastHit2D[] results, float distance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers)
            => RaycastNonAlloc(new Vector2(ray.origin.x, ray.origin.y), new Vector2(ray.direction.x, ray.direction.y), results, distance, layerMask);
        public static RaycastHit2D[] GetRayIntersectionAll(Ray ray, float distance = float.PositiveInfinity, int layerMask = DefaultRaycastLayers)
            => RaycastAll(new Vector2(ray.origin.x, ray.origin.y), new Vector2(ray.direction.x, ray.direction.y), distance, layerMask);

        static List<Collider2D> Overlap(Godot.Shape2D shape, Godot.Transform2D xf, int layerMask)
        {
            using var shapeOwner = shape;
            using var q = new Godot.PhysicsShapeQueryParameters2D { Shape = shape, Transform = xf, CollisionMask = (uint)layerMask, CollideWithAreas = true };
            var list = new List<Collider2D>();
            foreach (var d in Space.IntersectShape(q, 32))
            {
                var c = ColliderOf((Godot.GodotObject)d["collider"]);
                if (c != null && !list.Contains(c)) list.Add(c);
            }
            return list;
        }

        public static Collider2D[] OverlapCircleAll(Vector2 point, float radius, int layerMask = DefaultRaycastLayers)
            => Overlap(new Godot.CircleShape2D { Radius = radius * UnityConvert.PixelsPerUnit }, new Godot.Transform2D(0f, UnityConvert.ToGodot2(point)), layerMask).ToArray();
        public static Collider2D OverlapCircle(Vector2 point, float radius, int layerMask = DefaultRaycastLayers)
        { var a = OverlapCircleAll(point, radius, layerMask); return a.Length > 0 ? a[0] : null; }
        public static Collider2D[] OverlapBoxAll(Vector2 point, Vector2 size, float angle, int layerMask = DefaultRaycastLayers)
            => Overlap(new Godot.RectangleShape2D { Size = new Godot.Vector2(size.x, size.y) * UnityConvert.PixelsPerUnit }, new Godot.Transform2D(UnityConvert.ToGodotRadians(angle), UnityConvert.ToGodot2(point)), layerMask).ToArray();
        public static Collider2D OverlapBox(Vector2 point, Vector2 size, float angle, int layerMask = DefaultRaycastLayers)
        { var a = OverlapBoxAll(point, size, angle, layerMask); return a.Length > 0 ? a[0] : null; }
    }
}
