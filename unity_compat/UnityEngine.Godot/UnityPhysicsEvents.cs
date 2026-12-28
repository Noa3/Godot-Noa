using System.Collections.Generic;

namespace UnityEngine
{
    public class Collision2D
    {
        public Collider2D collider { get; internal set; }
        public Collider2D otherCollider { get; internal set; }
        public GameObject gameObject => collider != null ? collider.gameObject : null;
        public Transform transform => gameObject != null ? gameObject.transform : null;
        public Rigidbody2D rigidbody => gameObject != null ? gameObject.GetComponent<Rigidbody2D>() : null;
        public Vector2 relativeVelocity { get; internal set; }
    }

    public class Collision
    {
        public Collider collider { get; internal set; }
        public Collider otherCollider { get; internal set; }
        public GameObject gameObject => collider != null ? collider.gameObject : null;
        public Transform transform => gameObject != null ? gameObject.transform : null;
        public Rigidbody rigidbody => gameObject != null ? gameObject.GetComponent<Rigidbody>() : null;
        public Vector3 relativeVelocity { get; internal set; }
    }

    // Unity's OnTriggerEnter/Stay/Exit and OnCollisionEnter/Stay/Exit (and the 2D versions) over the Godot signals of
    // Area2D/Area3D (triggers) and RigidBody2D/RigidBody3D (contacts). Both objects of a pair are notified, as in Unity.
    static class UnityPhysicsEvents
    {
        struct Pair { public GameObject self, other; public bool trigger, is2D; }
        static readonly List<Pair> active = new List<Pair>();

        static GameObject OwnerOf(Godot.Node n) => GameObject.OwnerOf(n);

        public static void Connect(Godot.Node node)
        {
            if (node.HasMeta("_unity_physics_connected")) return;
            node.SetMeta("_unity_physics_connected", true);
            switch (node)
            {
                case Godot.Area2D a:
                    a.BodyEntered += b => Enter(a, b, true, true, true);
                    a.BodyExited += b => Exit(a, b, true, true, true);
                    a.AreaEntered += b => Enter(a, b, true, true, false);
                    a.AreaExited += b => Exit(a, b, true, true, false);
                    break;
                case Godot.Area3D a:
                    a.BodyEntered += b => Enter(a, b, true, false, true);
                    a.BodyExited += b => Exit(a, b, true, false, true);
                    a.AreaEntered += b => Enter(a, b, true, false, false);
                    a.AreaExited += b => Exit(a, b, true, false, false);
                    break;
                case Godot.RigidBody2D r:
                    r.ContactMonitor = true; r.MaxContactsReported = System.Math.Max(r.MaxContactsReported, 8);
                    r.BodyEntered += b => Enter(r, b, false, true, true);
                    r.BodyExited += b => Exit(r, b, false, true, true);
                    break;
                case Godot.RigidBody3D r:
                    r.ContactMonitor = true; r.MaxContactsReported = System.Math.Max(r.MaxContactsReported, 8);
                    r.BodyEntered += b => Enter(r, b, false, false, true);
                    r.BodyExited += b => Exit(r, b, false, false, true);
                    break;
            }
        }

        static void Enter(Godot.Node self, Godot.Node other, bool trigger, bool is2D, bool otherIsBody)
        {
            var a = OwnerOf(self); var b = OwnerOf(other);
            if (a == null || b == null || a == b) return;
            Notify(a, b, trigger, is2D, "Enter", true);
            // The other object is told too unless it reports this contact itself (an area or a rigid body).
            bool otherReports = other is Godot.Area2D || other is Godot.Area3D || (!trigger && (other is Godot.RigidBody2D || other is Godot.RigidBody3D));
            if (!otherReports) Notify(b, a, trigger, is2D, "Enter", true);
        }

        static void Exit(Godot.Node self, Godot.Node other, bool trigger, bool is2D, bool otherIsBody)
        {
            var a = OwnerOf(self); var b = OwnerOf(other);
            if (a == null || b == null || a == b) return;
            Notify(a, b, trigger, is2D, "Exit", false);
            bool otherReports = other is Godot.Area2D || other is Godot.Area3D || (!trigger && (other is Godot.RigidBody2D || other is Godot.RigidBody3D));
            if (!otherReports) Notify(b, a, trigger, is2D, "Exit", false);
        }

        static void Notify(GameObject target, GameObject other, bool trigger, bool is2D, string phase, bool add)
        {
            if (!target.IsAliveForMessages) return;
            if (phase == "Enter") active.Add(new Pair { self = target, other = other, trigger = trigger, is2D = is2D });
            else active.RemoveAll(p => p.self == target && p.other == other && p.trigger == trigger);
            Send(target, other, trigger, is2D, phase);
        }

        static void Send(GameObject target, GameObject other, bool trigger, bool is2D, string phase)
        {
            string name = (trigger ? "OnTrigger" : "OnCollision") + phase + (is2D ? "2D" : "");
            object arg;
            if (is2D)
            {
                var col = other.GetComponent<Collider2D>() ?? other.AddBuiltin<Collider2D>();
                arg = trigger ? (object)col : new Collision2D { collider = col, otherCollider = target.GetComponent<Collider2D>() };
            }
            else
            {
                var col = other.GetComponent<Collider>() ?? other.AddBuiltin<Collider>();
                arg = trigger ? (object)col : new Collision { collider = col, otherCollider = target.GetComponent<Collider>() };
            }
            foreach (var c in target.AllComponents())
                if (c is MonoBehaviour mb) mb.SendMessageInternal(name, arg);
        }

        // Stay messages, once per physics step.
        public static void Tick()
        {
            active.RemoveAll(p => !p.self.IsAliveForMessages || !p.other.IsAliveForMessages);
            foreach (var p in active.ToArray()) Send(p.self, p.other, p.trigger, p.is2D, "Stay");
        }
    }
}
