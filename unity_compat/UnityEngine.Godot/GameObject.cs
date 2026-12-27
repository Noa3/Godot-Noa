using System;
using System.Collections.Generic;

namespace UnityEngine
{
    public class Object
    {
        public string name { get; set; }
        public static void Destroy(Object obj, float t = 0f)
        {
            if (obj is GameObject go) go.DestroyInternal(t);
            else if (obj is Component c) c.gameObject.DestroyComponent(c, t);
        }
        public static void DontDestroyOnLoad(Object target) { }
        public static implicit operator bool(Object o) => o != null && o.IsAlive();
        internal virtual bool IsAlive() => true;
    }

    public class GameObject : Object
    {
        // One GameObject wraps one Godot Node3D. Several scripts on one Unity object live in
        // UnityBehaviourHost child nodes and resolve back to this GameObject.
        internal readonly Godot.Node3D node;
        readonly List<Component> components = new List<Component>();
        static readonly Dictionary<Godot.Node3D, GameObject> registry = new Dictionary<Godot.Node3D, GameObject>();
        bool destroyed;

        GameObject(Godot.Node3D node) { this.node = node; name = node.Name; }

        public static GameObject FromNode(Godot.Node3D node)
        {
            if (node == null) return null;
            if (!registry.TryGetValue(node, out var go))
            {
                go = new GameObject(node);
                registry[node] = go;
                node.TreeExited += () => { go.destroyed = true; registry.Remove(node); };
            }
            return go;
        }

        public GameObject(string name)
        {
            node = new Godot.Node3D { Name = name };
            this.name = name;
            registry[node] = this;
            // Added to the scene by the host at the end of the frame (see UnityRuntime.AddToScene).
            UnityRuntime.AddToScene(node);
        }

        internal override bool IsAlive() => !destroyed && Godot.GodotObject.IsInstanceValid(node);

        public Transform transform => GetOrAddBuiltin<Transform>();
        public bool activeSelf => node.Visible;
        public bool activeInHierarchy => node.IsVisibleInTree();
        public void SetActive(bool value) => node.Visible = value;
        public string tag
        {
            get => node.HasMeta("unity_tag") ? (string)node.GetMeta("unity_tag") : "Untagged";
            set => node.SetMeta("unity_tag", value);
        }
        public int layer
        {
            get => node.HasMeta("unity_layer") ? (int)node.GetMeta("unity_layer") : 0;
            set => node.SetMeta("unity_layer", value);
        }
        public bool CompareTag(string t) => tag == t;

        T GetOrAddBuiltin<T>() where T : Component, new()
        {
            foreach (var c in components) if (c is T t) return t;
            var created = new T();
            created.Attach(this);
            components.Add(created);
            return created;
        }

        public T AddComponent<T>() where T : Component, new()
        {
            var c = new T();
            c.Attach(this);
            components.Add(c);
            if (c is MonoBehaviour mb) UnityRuntime.RegisterBehaviour(mb);
            return c;
        }

        public T GetComponent<T>() where T : class
        {
            if (typeof(T) == typeof(Transform)) return transform as T;
            foreach (var c in components) if (c is T t) return t;
            return CreateBuiltin(typeof(T)) as T;
        }

        // Wraps the matching Godot node for built-in Unity components on first access.
        Component CreateBuiltin(Type t)
        {
            Component c = null;
            if (typeof(Rigidbody).IsAssignableFrom(t) && node is Godot.RigidBody3D) c = new Rigidbody();
            else if (typeof(Camera).IsAssignableFrom(t) && (node is Godot.Camera3D || HasChild<Godot.Camera3D>())) c = new Camera();
            else if (typeof(Collider).IsAssignableFrom(t) && HasChild<Godot.CollisionShape3D>()) c = new Collider();
            else if (typeof(Animator).IsAssignableFrom(t) && HasChild<Godot.AnimationTree>()) c = new Animator();
            if (c == null) return null;
            c.Attach(this);
            components.Add(c);
            return c;
        }
        bool HasChild<N>() where N : Godot.Node { foreach (var ch in node.GetChildren()) if (ch is N) return true; return false; }
        internal T AddBuiltin<T>() where T : Component, new() { var c = new T(); c.Attach(this); components.Add(c); return c; }
        public bool TryGetComponent<T>(out T component) where T : class { component = GetComponent<T>(); return component != null; }
        public T GetComponentInChildren<T>() where T : class
        {
            var own = GetComponent<T>();
            if (own != null) return own;
            foreach (var child in transform.Children()) { var r = child.gameObject.GetComponentInChildren<T>(); if (r != null) return r; }
            return null;
        }
        public T GetComponentInParent<T>() where T : class
        {
            for (var go = this; go != null; go = go.transform.parent?.gameObject)
            {
                var r = go.GetComponent<T>();
                if (r != null) return r;
            }
            return null;
        }

        internal void RegisterExisting(Component c) { components.Add(c); }

        internal void DestroyComponent(Component c, float delay)
        {
            UnityRuntime.After(delay, () =>
            {
                components.Remove(c);
                if (c is MonoBehaviour mb) UnityRuntime.UnregisterBehaviour(mb);
            });
        }
        internal void DestroyInternal(float delay)
        {
            UnityRuntime.After(delay, () => { if (IsAlive()) node.QueueFree(); });
        }

        public static GameObject Find(string name)
        {
            var root = UnityRuntime.Tree?.CurrentScene;
            var n = root?.FindChild(name, true, false) as Godot.Node3D;
            return FromNode(n);
        }
        public static GameObject FindWithTag(string tag)
        {
            foreach (var n in UnityRuntime.Tree.CurrentScene.FindChildren("*", "Node3D", true, false))
                if (n is Godot.Node3D n3 && n3.HasMeta("unity_tag") && (string)n3.GetMeta("unity_tag") == tag) return FromNode(n3);
            return null;
        }
    }
}
