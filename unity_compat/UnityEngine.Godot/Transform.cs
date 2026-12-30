using System.Collections;
using System.Collections.Generic;

namespace UnityEngine
{
    public partial class Component : Object
    {
        public GameObject gameObject { get; private set; }
        public Transform transform => gameObject.transform;
        public string tag { get => gameObject.tag; set => gameObject.tag = value; }
        internal void Attach(GameObject go) { gameObject = go; name = go.name; OnAttached(); }
        // For components in other assemblies of the compat layer that need to create their native node when AddComponent adds them.
        protected virtual void OnAttached() { }
        public bool CompareTag(string t) => gameObject.CompareTag(t);
        public T GetComponent<T>() where T : class => gameObject.GetComponent<T>();
        public T GetComponentInChildren<T>() where T : class => gameObject.GetComponentInChildren<T>();
        public T GetComponentInParent<T>() where T : class => gameObject.GetComponentInParent<T>();
        public bool TryGetComponent<T>(out T c) where T : class => gameObject.TryGetComponent(out c);
        internal override bool IsAlive() => !removed && (ReferenceEquals(gameObject, null) || gameObject.IsAlive()); // Not attached yet counts as alive.
    }

    public partial class Transform : Component, IEnumerable
    {
        // 3D scenes use a Node3D, imported 2D scenes a Node2D (units and y-up as in Unity, converted at the border).
        Godot.Node3D n => gameObject.node3;
        Godot.Node2D n2 => gameObject.node2;
        bool is2D => gameObject.is2D;
        Godot.Node node => gameObject.node;
        // uGUI objects (Control): positions are screen pixels, y up, like a Unity overlay Canvas.
        Godot.Control ctl => gameObject.node as Godot.Control;
        Vector3 UIPosition { get { var c = ctl; var p = c.GetGlobalRect().Position + c.PivotOffset; return new Vector3(p.X, c.GetViewportRect().Size.Y - p.Y, 0f); } }

        public Vector3 position
        {
            get => ctl != null ? UIPosition : is2D ? UnityConvert.ToUnity2D3(n2.GlobalPosition) : UnityConvert.ToUnity(n.GlobalPosition);
            set { if (ctl != null) { var d = value - UIPosition; ctl.Position += new Godot.Vector2(d.x, -d.y); } else if (is2D) n2.GlobalPosition = UnityConvert.ToGodot2(new Vector2(value.x, value.y)); else n.GlobalPosition = UnityConvert.ToGodot(value); }
        }
        public Vector3 localPosition
        {
            get => ctl != null ? new Vector3(ctl.Position.X, -ctl.Position.Y, 0f) : is2D ? UnityConvert.ToUnity2D3(n2.Position) : UnityConvert.ToUnity(n.Position);
            set { if (ctl != null) ctl.Position = new Godot.Vector2(value.x, -value.y); else if (is2D) n2.Position = UnityConvert.ToGodot2(new Vector2(value.x, value.y)); else n.Position = UnityConvert.ToGodot(value); }
        }
        // An object scaled to zero on an axis has no rotation in its basis: the local rotation stands in (no NaN, no engine error).
        static Godot.Quaternion SafeRotation(Godot.Basis b, Godot.Node3D n)
        {
            if (b.Column0.LengthSquared() < 1e-12f || b.Column1.LengthSquared() < 1e-12f || b.Column2.LengthSquared() < 1e-12f) return n.Quaternion;
            return b.GetRotationQuaternion();
        }
        public Quaternion rotation
        {
            get => is2D ? Quaternion.Euler(0f, 0f, UnityConvert.ToUnityDegrees(n2.GlobalRotation)) : UnityConvert.ToUnity(SafeRotation(n.GlobalTransform.Basis, n));
            set
            {
                if (is2D) { n2.GlobalRotation = UnityConvert.ToGodotRadians(value.eulerAngles.z); return; }
                var t = n.GlobalTransform;
                n.GlobalTransform = new Godot.Transform3D(new Godot.Basis(UnityConvert.ToGodot(value)).Scaled(t.Basis.Scale), t.Origin);
            }
        }
        public Quaternion localRotation
        {
            get => ctl != null ? Quaternion.Euler(0f, 0f, UnityConvert.ToUnityDegrees(ctl.Rotation)) : is2D ? Quaternion.Euler(0f, 0f, UnityConvert.ToUnityDegrees(n2.Rotation)) : UnityConvert.ToUnity(n.Quaternion);
            set { if (ctl != null) ctl.Rotation = UnityConvert.ToGodotRadians(value.eulerAngles.z); else if (is2D) n2.Rotation = UnityConvert.ToGodotRadians(value.eulerAngles.z); else n.Quaternion = UnityConvert.ToGodot(value); }
        }
        public Vector3 eulerAngles { get => rotation.eulerAngles; set => rotation = Quaternion.Euler(value); }
        public Vector3 localEulerAngles { get => localRotation.eulerAngles; set => localRotation = Quaternion.Euler(value); }
        public Vector3 localScale
        {
            get => ctl != null ? new Vector3(ctl.Scale.X, ctl.Scale.Y, 1f) : is2D ? new Vector3(n2.Scale.X, n2.Scale.Y, 1f) : new Vector3(n.Scale.X, n.Scale.Y, n.Scale.Z);
            set { if (ctl != null) ctl.Scale = new Godot.Vector2(value.x, value.y); else if (is2D) n2.Scale = new Godot.Vector2(value.x, value.y); else { if (UnityTrace.ScaleWrites && (value.x == 0f || value.y == 0f || value.z == 0f)) UnityTrace.ZeroScaleSet(this, value); n.Scale = new Godot.Vector3(value.x, value.y, value.z); } }
        }
        public Vector3 lossyScale => is2D ? new Vector3(n2.GlobalScale.X, n2.GlobalScale.Y, 1f) : new Vector3(n.GlobalTransform.Basis.Scale.X, n.GlobalTransform.Basis.Scale.Y, n.GlobalTransform.Basis.Scale.Z);

        public Vector3 forward { get => rotation * Vector3.forward; set => rotation = Quaternion.LookRotation(value); }
        public Vector3 right { get => rotation * Vector3.right; set => rotation = Quaternion.FromToRotation(Vector3.right, value) * rotation; }
        public Vector3 up { get => rotation * Vector3.up; set => rotation = Quaternion.FromToRotation(Vector3.up, value) * rotation; }

        public Transform parent
        {
            get { var p = node.GetParent(); return p != null && GameObject.IsGameObjectNode(p) ? GameObject.FromNode(p).transform : null; }
            set => SetParent(value);
        }
        public Transform root
        {
            get { var t = this; while (t.parent != null) t = t.parent; return t; }
        }
        // The node a parentless object of the scene that holds "n" belongs to: the scene root that already is its ancestor (the
        // current scene or an additively loaded one), or null when "n" already is at the top of its scene.
        static Godot.Node SceneContainerOf(Godot.Node n)
        {
            var tree = UnityRuntime.Tree;
            var parent = n.GetParent();
            if (tree == null || parent == null) return tree?.CurrentScene;
            if (parent == tree.Root || !GameObject.IsGameObjectNode(parent)) return null;
            // Go up through the objects until the scene root (the one below the tree root) or a plain container node.
            var top = parent;
            while (true)
            {
                var up = top.GetParent();
                if (up == null || up == tree.Root || !GameObject.IsGameObjectNode(up)) break;
                top = up;
            }
            var container = top.GetParent();
            // A plain container (scene root without object data) takes the object; a scene root that is an object itself does too.
            return container != null && container != tree.Root ? container : top;
        }
        public void SetParent(Transform p, bool worldPositionStays = true)
        {
            var old = node.GetParent();
            var newParent = p != null ? p.node : SceneContainerOf(node);
            // Already at the top of its own scene (a scene root, also an additively loaded or persistent one): nothing to move.
            if (p == null && newParent == null) return;
            if (newParent == null || old == newParent) return;
            // Like Unity: a transform cannot become its own child or a child of its descendants (that used to orphan the node).
            if (newParent == node || node.IsAncestorOf(newParent))
            {
                Debug.LogError($"Cannot set the parent of the GameObject '{node.Name}' to itself or to one of its children.");
                return;
            }
            if (!Godot.GodotObject.IsInstanceValid(newParent) || newParent.IsQueuedForDeletion() && p == null) return;
            Godot.Transform3D world3 = default; Godot.Transform2D world2 = default;
            if (worldPositionStays && ctl == null) { if (is2D) world2 = n2.GlobalTransform; else world3 = n.GlobalTransform; }
            // A failed AddChild (the new parent is busy with its children) must not leave the node without a parent.
            GameObject.moving++;
            try
            {
                old?.RemoveChild(node);
                newParent.AddChild(node);
                if (node.GetParent() == null && old != null && Godot.GodotObject.IsInstanceValid(old)) old.AddChild(node);
            }
            finally { GameObject.moving--; }
            if (node.GetParent() == null)
            {
                Debug.LogError($"The GameObject '{node.Name}' could not be moved below '{newParent.Name}'.");
                return;
            }
            if (worldPositionStays && ctl == null && node.IsInsideTree()) { if (is2D) n2.GlobalTransform = world2; else n.GlobalTransform = world3; }
        }
        public int childCount => CountChildren();
        int CountChildren() { int c = 0; foreach (var ch in node.GetChildren()) if (GameObject.IsGameObjectNode(ch)) c++; return c; }
        public Transform GetChild(int index)
        {
            int i = 0;
            foreach (var ch in node.GetChildren())
                if (GameObject.IsGameObjectNode(ch)) { if (i++ == index) return GameObject.FromNode(ch).transform; }
            throw new System.ArgumentOutOfRangeException(nameof(index));
        }
        internal IEnumerable<Transform> Children() { for (int i = 0; i < childCount; i++) yield return GetChild(i); }
        public IEnumerator GetEnumerator() => Children().GetEnumerator();
        public Transform Find(string path)
        {
            var found = node.GetNodeOrNull(path);
            return found != null && GameObject.IsGameObjectNode(found) ? GameObject.FromNode(found).transform : null;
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
        public void Rotate(Vector3 axis, float angle, Space relativeTo = Space.Self)
        {
            var q = Quaternion.AngleAxis(angle, axis.normalized);
            if (relativeTo == Space.Self) localRotation = localRotation * q;
            else rotation = q * rotation;
        }
        public void SetPositionAndRotation(Vector3 position, Quaternion rotation) { this.position = position; this.rotation = rotation; }
        public void SetLocalPositionAndRotation(Vector3 localPosition, Quaternion localRotation) { this.localPosition = localPosition; this.localRotation = localRotation; }
        // Position among the siblings that are GameObjects.
        public int GetSiblingIndex()
        {
            var p = node.GetParent();
            if (p == null) return 0;
            int i = 0;
            foreach (var ch in p.GetChildren()) { if (ch == node) return i; if (GameObject.IsGameObjectNode(ch)) i++; }
            return 0;
        }
        public void SetSiblingIndex(int index)
        {
            var p = node.GetParent();
            if (p == null) return;
            var others = new List<Godot.Node>();
            foreach (var ch in p.GetChildren()) if (ch != node && GameObject.IsGameObjectNode(ch)) others.Add(ch);
            index = Mathf.Clamp(index < 0 ? others.Count : index, 0, others.Count);
            p.MoveChild(node, index < others.Count ? others[index].GetIndex() : p.GetChildCount() - 1);
        }
        public void SetAsFirstSibling() => SetSiblingIndex(0);
        public void SetAsLastSibling() => SetSiblingIndex(int.MaxValue);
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
