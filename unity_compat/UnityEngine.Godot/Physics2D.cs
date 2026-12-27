using System;

namespace UnityEngine
{
    public enum ForceMode2D { Force, Impulse }
    public enum RigidbodyType2D { Dynamic, Kinematic, Static }

    // Unity's 2D physics components over the imported Godot 2D nodes. Units and y-up are Unity's; the border to Godot
    // converts (100 pixels per unit, y down, clockwise rotation).
    public class Rigidbody2D : Component
    {
        Godot.RigidBody2D body => gameObject.node as Godot.RigidBody2D;
        public Vector2 velocity { get => Convert.ToUnity2(body.LinearVelocity); set => body.LinearVelocity = Convert.ToGodot2(value); }
        // Degrees per second, counter-clockwise positive.
        public float angularVelocity { get => Convert.ToUnityDegrees(body.AngularVelocity); set => body.AngularVelocity = Convert.ToGodotRadians(value); }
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
        public Vector2 position { get => Convert.ToUnity2(body.GlobalPosition); set => body.GlobalPosition = Convert.ToGodot2(value); }
        public float rotation { get => Convert.ToUnityDegrees(body.GlobalRotation); set => body.GlobalRotation = Convert.ToGodotRadians(value); }
        public void MovePosition(Vector2 p) => position = p;
        public void MoveRotation(float degrees) => rotation = degrees;

        public void AddForce(Vector2 force, ForceMode2D mode = ForceMode2D.Force)
        {
            var f = Convert.ToGodot2(force);
            if (mode == ForceMode2D.Impulse) body.ApplyCentralImpulse(f); else body.ApplyCentralForce(f);
        }
        public void AddTorque(float torque, ForceMode2D mode = ForceMode2D.Force)
        {
            // Counter-clockwise positive in Unity; Godot's y-down rotation is clockwise positive.
            float t = -torque * Convert.PixelsPerUnit * Convert.PixelsPerUnit;
            if (mode == ForceMode2D.Impulse) body.ApplyTorqueImpulse(t); else body.ApplyTorque(t);
        }
    }

    public class Collider2D : Component
    {
        Godot.CollisionShape2D shape
        {
            get
            {
                foreach (var c in gameObject.node.GetChildren()) if (c is Godot.CollisionShape2D s) return s;
                return null;
            }
        }
        public bool enabled { get => shape != null && !shape.Disabled; set { var s = shape; if (s != null) s.Disabled = !value; } }
        public bool isTrigger => gameObject.node is Godot.Area2D;
        public Rigidbody2D attachedRigidbody => gameObject.GetComponent<Rigidbody2D>();
    }
    public class BoxCollider2D : Collider2D { }
    public class CircleCollider2D : Collider2D { }
}
