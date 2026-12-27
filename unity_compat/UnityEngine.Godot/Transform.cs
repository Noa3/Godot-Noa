using System.Collections;
using System.Collections.Generic;

namespace UnityEngine
{
    public class Component : Object
    {
        public GameObject gameObject { get; private set; }
        public Transform transform => gameObject.transform;
        public string tag { get => gameObject.tag; set => gameObject.tag = value; }
        internal void Attach(GameObject go) { gameObject = go; name = go.name; }
        public bool CompareTag(string t) => gameObject.CompareTag(t);
        public T GetComponent<T>() where T : class => gameObject.GetComponent<T>();
        public T GetComponentInChildren<T>() where T : class => gameObject.GetComponentInChildren<T>();
        public T GetComponentInParent<T>() where T : class => gameObject.GetComponentInParent<T>();
        public bool TryGetComponent<T>(out T c) where T : class => gameObject.TryGetComponent(out c);
        internal override bool IsAlive() => gameObject != null && gameObject.IsAlive();
    }

    public class Transform : Component, IEnumerable
    {
        Godot.Node3D n => gameObject.node;

        public Vector3 position
        {
            get => Convert.ToUnity(n.GlobalPosition);
            set => n.GlobalPosition = Convert.ToGodot(value);
        }
        public Vector3 localPosition
        {
            get => Convert.ToUnity(n.Position);
            set => n.Position = Convert.ToGodot(value);
        }
        public Quaternion rotation
        {
            get => Convert.ToUnity(n.GlobalTransform.Basis.GetRotationQuaternion());
            set
            {
                var t = n.GlobalTransform;
                n.GlobalTransform = new Godot.Transform3D(new Godot.Basis(Convert.ToGodot(value)).Scaled(t.Basis.Scale), t.Origin);
            }
        }
        public Quaternion localRotation
        {
            get => Convert.ToUnity(n.Quaternion);
            set => n.Quaternion = Convert.ToGodot(value);
        }
        public Vector3 eulerAngles { get => rotation.eulerAngles; set => rotation = Quaternion.Euler(value); }
        public Vector3 localEulerAngles { get => localRotation.eulerAngles; set => localRotation = Quaternion.Euler(value); }
        public Vector3 localScale
        {
            get => new Vector3(n.Scale.X, n.Scale.Y, n.Scale.Z);
            set => n.Scale = new Godot.Vector3(value.x, value.y, value.z);
        }
        public Vector3 lossyScale => new Vector3(n.GlobalTransform.Basis.Scale.X, n.GlobalTransform.Basis.Scale.Y, n.GlobalTransform.Basis.Scale.Z);

        public Vector3 forward { get => rotation * Vector3.forward; set => rotation = Quaternion.LookRotation(value); }
        public Vector3 right => rotation * Vector3.right;
        public Vector3 up => rotation * Vector3.up;

        public Transform parent
        {
            get => n.GetParent() is Godot.Node3D p ? GameObject.FromNode(p).transform : null;
            set => SetParent(value);
        }
        public Transform root
        {
            get { var t = this; while (t.parent != null) t = t.parent; return t; }
        }
        public void SetParent(Transform p, bool worldPositionStays = true)
        {
            var world = n.GlobalTransform;
            n.GetParent()?.RemoveChild(n);
            if (p != null) p.n.AddChild(n);
            else UnityRuntime.Tree.CurrentScene.AddChild(n);
            if (worldPositionStays) n.GlobalTransform = world;
        }
        public int childCount => CountChildren();
        int CountChildren() { int c = 0; foreach (var ch in n.GetChildren()) if (ch is Godot.Node3D && !(ch is UnityBehaviourHost)) c++; return c; }
        public Transform GetChild(int index)
        {
            int i = 0;
            foreach (var ch in n.GetChildren())
                if (ch is Godot.Node3D n3 && !(ch is UnityBehaviourHost)) { if (i++ == index) return GameObject.FromNode(n3).transform; }
            throw new System.ArgumentOutOfRangeException(nameof(index));
        }
        internal IEnumerable<Transform> Children() { for (int i = 0; i < childCount; i++) yield return GetChild(i); }
        public IEnumerator GetEnumerator() => Children().GetEnumerator();
        public Transform Find(string path)
        {
            var found = n.GetNodeOrNull<Godot.Node3D>(path);
            return found == null ? null : GameObject.FromNode(found).transform;
        }

        public void Translate(Vector3 translation, Space relativeTo = Space.Self)
        {
            if (relativeTo == Space.Self) position += rotation * translation;
            else position += translation;
        }
        public void Rotate(Vector3 eulers, Space relativeTo = Space.Self)
        {
            var q = Quaternion.Euler(eulers);
            if (relativeTo == Space.Self) localRotation = localRotation * q;
            else rotation = q * rotation;
        }
        public void Rotate(float xAngle, float yAngle, float zAngle, Space relativeTo = Space.Self) => Rotate(new Vector3(xAngle, yAngle, zAngle), relativeTo);
        public void RotateAround(Vector3 point, Vector3 axis, float angle)
        {
            var q = Quaternion.AngleAxis(angle, axis);
            var v = q * (position - point);
            position = point + v;
            rotation = q * rotation;
        }
        public void LookAt(Vector3 worldPosition) => LookAt(worldPosition, Vector3.up);
        public void LookAt(Vector3 worldPosition, Vector3 worldUp) => rotation = Quaternion.LookRotation(worldPosition - position, worldUp);
        public void LookAt(Transform target) => LookAt(target.position);
        public Vector3 TransformPoint(Vector3 p) => position + rotation * Vector3.Scale(lossyScale, p);
        public Vector3 InverseTransformPoint(Vector3 p) { var s = lossyScale; var v = Quaternion.Inverse(rotation) * (p - position); return new Vector3(v.x / s.x, v.y / s.y, v.z / s.z); }
        public Vector3 TransformDirection(Vector3 d) => rotation * d;
        public Vector3 InverseTransformDirection(Vector3 d) => Quaternion.Inverse(rotation) * d;
    }

    public enum Space { World, Self }
}
