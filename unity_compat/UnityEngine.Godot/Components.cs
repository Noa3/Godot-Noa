using System;
using System.Collections.Generic;

namespace UnityEngine
{
    public enum ForceMode { Force, Impulse, VelocityChange, Acceleration }

    // Built-in components are thin wrappers over the Godot node of their GameObject (created on first GetComponent).
    public class Rigidbody : Component
    {
        Godot.RigidBody3D body => gameObject.node as Godot.RigidBody3D;
        public Vector3 velocity { get => Convert.ToUnity(Godot.PhysicsServer3D.BodyGetState(body.GetRid(), Godot.PhysicsServer3D.BodyState.LinearVelocity).AsVector3()); set => body.LinearVelocity = Convert.ToGodot(value); }
        public Vector3 angularVelocity { get => Convert.ToUnity(Godot.PhysicsServer3D.BodyGetState(body.GetRid(), Godot.PhysicsServer3D.BodyState.AngularVelocity).AsVector3()); set => body.AngularVelocity = Convert.ToGodot(value); }
        public float mass { get => body.Mass; set => body.Mass = value; }
        public float drag { get => body.LinearDamp; set => body.LinearDamp = value; }
        public float angularDrag { get => body.AngularDamp; set => body.AngularDamp = value; }
        public bool useGravity { get => body.GravityScale != 0f; set => body.GravityScale = value ? 1f : 0f; }
        public bool isKinematic
        {
            get => body.Freeze && body.FreezeMode == Godot.RigidBody3D.FreezeModeEnum.Kinematic;
            set { body.FreezeMode = Godot.RigidBody3D.FreezeModeEnum.Kinematic; body.Freeze = value; }
        }
        public Vector3 position { get => transform.position; set => transform.position = value; }
        public Quaternion rotation { get => transform.rotation; set => transform.rotation = value; }
        public void MovePosition(Vector3 p) => transform.position = p;
        public void MoveRotation(Quaternion q) => transform.rotation = q;

        public void AddForce(Vector3 force, ForceMode mode = ForceMode.Force)
        {
            var f = Convert.ToGodot(force);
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
        public bool isTrigger => gameObject.node is Godot.Area3D;
        public Rigidbody attachedRigidbody => gameObject.GetComponent<Rigidbody>();
    }
    public class BoxCollider : Collider { }
    public class SphereCollider : Collider { }
    public class CapsuleCollider : Collider { }
    public class MeshCollider : Collider { }

    public class Camera : Behaviour
    {
        Godot.Camera3D cam
        {
            get
            {
                if (gameObject.node is Godot.Camera3D c) return c;
                foreach (var ch in gameObject.node.GetChildren()) if (ch is Godot.Camera3D cc) return cc;
                return null;
            }
        }
        public static Camera main
        {
            get
            {
                var c = UnityRuntime.Tree?.Root.GetViewport().GetCamera3D();
                if (c == null) return null;
                var go = GameObject.FromNode(c.GetParent() is Godot.Node3D p && c.Name != "Camera" ? c : (c.GetParent() as Godot.Node3D ?? c));
                return go.GetComponent<Camera>();
            }
        }
        public float fieldOfView { get => cam.Fov; set => cam.Fov = value; }
        public float nearClipPlane { get => cam.Near; set => cam.Near = value; }
        public float farClipPlane { get => cam.Far; set => cam.Far = value; }
        public bool orthographic
        {
            get => cam.Projection == Godot.Camera3D.ProjectionType.Orthogonal;
            set => cam.Projection = value ? Godot.Camera3D.ProjectionType.Orthogonal : Godot.Camera3D.ProjectionType.Perspective;
        }
        public float orthographicSize { get => cam.Size * 0.5f; set => cam.Size = value * 2f; }
        public Vector3 ScreenToWorldPoint(Vector3 screen)
        {
            var origin = cam.ProjectPosition(new Godot.Vector2(screen.x, screen.y), screen.z);
            return Convert.ToUnity(origin);
        }
        public Vector3 WorldToScreenPoint(Vector3 world)
        {
            var p = cam.UnprojectPosition(Convert.ToGodot(world));
            float depth = -cam.ToLocal(Convert.ToGodot(world)).Z;
            return new Vector3(p.X, p.Y, depth);
        }
        public Ray ScreenPointToRay(Vector3 screen)
        {
            var from = cam.ProjectRayOrigin(new Godot.Vector2(screen.x, screen.y));
            var dir = cam.ProjectRayNormal(new Godot.Vector2(screen.x, screen.y));
            return new Ray(Convert.ToUnity(from), Convert.ToUnity(dir));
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

    public static class Physics
    {
        public const int DefaultRaycastLayers = ~(1 << 2);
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
            var q = Godot.PhysicsRayQueryParameters3D.Create(Convert.ToGodot(origin), Convert.ToGodot(origin + direction * len), (uint)layerMask);
            var r = Space.IntersectRay(q);
            if (r.Count == 0) return false;
            var pos = Convert.ToUnity((Godot.Vector3)r["position"]);
            hit.point = pos;
            hit.normal = Convert.ToUnity((Godot.Vector3)r["normal"]);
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

        public static Collider[] OverlapSphere(Vector3 position, float radius, int layerMask = DefaultRaycastLayers)
        {
            var shape = new Godot.SphereShape3D { Radius = radius };
            var q = new Godot.PhysicsShapeQueryParameters3D
            {
                Shape = shape,
                Transform = new Godot.Transform3D(Godot.Basis.Identity, Convert.ToGodot(position)),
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
