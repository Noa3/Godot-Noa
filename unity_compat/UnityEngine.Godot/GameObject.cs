using System;
using System.Collections.Generic;

namespace UnityEngine
{
    public partial class Object
    {
        public string name { get; set; }
        public static void Destroy(Object obj, float t = 0f)
        {
            UnityTrace.Destroy(obj);
            if (obj is GameObject go) go.DestroyInternal(t);
            else if (obj is Component c) c.gameObject.DestroyComponent(c, t);
        }
        // The object (its root, like in Unity) is moved below the tree root so it outlives the scene that created it.
        public static void DontDestroyOnLoad(Object target)
        {
            GameObject go = target as GameObject ?? (target as Component)?.gameObject;
            var tree = UnityRuntime.Tree;
            if (go == null || go.node == null || tree == null) return;
            var top = go.node;
            // Only this object and its children become persistent, not the scene around it: climb to the topmost object that is
            // not a scene root itself (the current scene or an additively loaded one).
            bool IsSceneRoot(Godot.Node n) => n == tree.CurrentScene || UnityRuntime.AdditiveRoots.Contains(n);
            while (!IsSceneRoot(top) && top.GetParent() != null && top.GetParent() != tree.Root && !IsSceneRoot(top.GetParent()) && GameObject.IsGameObjectNode(top.GetParent())) top = top.GetParent();
            // The object is the root of an additively loaded scene: it stays where it is, but the scene no longer owns it, so unloading
            // the scene keeps it.
            if (UnityRuntime.AdditiveRoots.Remove(top)) return;
            if (top.GetParent() == tree.Root) return;
            // Any other object is only marked: it stays below its scene (names, order and the objects around it unchanged, no
            // re-entering the tree) and is moved below the tree root when its scene goes away (UnityRuntime.RescuePersistent).
            top.SetMeta("unity_persistent", true);
            // Below the main scene (the one a scene change replaces) the object moves right away, as it always did.
            var scene = top.GetParent();
            if (scene == tree.CurrentScene)
                Godot.Callable.From(() => { if (Godot.GodotObject.IsInstanceValid(top) && top.GetParent() == scene) UnityRuntime.RescueOne(top); }).CallDeferred();
        }

        // Instantiate: a prefab asset (imported .prefab scene) or a clone of an object in the scene.
        public static GameObject Instantiate(GameObject original) => InstantiateGo(original, null, null, null);
        public static GameObject Instantiate(GameObject original, Vector3 position, Quaternion rotation) => InstantiateGo(original, position, rotation, null);
        public static GameObject Instantiate(GameObject original, Transform parent) => InstantiateGo(original, null, null, parent);
        public static T Instantiate<T>(T original) where T : Object => (T)InstantiateAny(original, null, null);
        public static T Instantiate<T>(T original, Vector3 position, Quaternion rotation) where T : Object => (T)InstantiateAny(original, position, rotation);
        public static GameObject Instantiate(GameObject original, Vector3 position, Quaternion rotation, Transform parent) => InstantiateGo(original, position, rotation, parent);
        public static GameObject Instantiate(GameObject original, Transform parent, bool instantiateInWorldSpace) => InstantiateGo(original, null, null, parent);
        public static T Instantiate<T>(T original, Transform parent) where T : Object => (T)InstantiateAny(original, null, null, parent);
        public static T Instantiate<T>(T original, Vector3 position, Quaternion rotation, Transform parent) where T : Object => (T)InstantiateAny(original, position, rotation, parent);
        static Object InstantiateAny(Object original, Vector3? p, Quaternion? r, Transform parent = null)
        {
            if (original is GameObject go) return InstantiateGo(go, p, r, parent);
            if (original is Component c)
            {
                var clone = InstantiateGo(c.gameObject, p, r, parent);
                return (Object)clone.GetComponentOfType(c.GetType());
            }
            if (original is ScriptableObject so) return CloneScriptable(so);
            throw new System.ArgumentException("Instantiate needs a GameObject, a component or a ScriptableObject.");
        }

        // Instantiate of a ScriptableObject: a new instance of the same class with the serialized fields copied (lists, arrays and
        // [Serializable] classes are copied, references to other objects stay), as Unity clones an asset.
        static ScriptableObject CloneScriptable(ScriptableObject original)
        {
            var copy = (ScriptableObject)System.Activator.CreateInstance(original.GetType(), true);
            CopySerializedFields(original, copy);
            copy.name = original.name + "(Clone)";
            return copy;
        }

        static void CopySerializedFields(object from, object to)
        {
            for (var type = from.GetType(); type != null && type != typeof(ScriptableObject) && type != typeof(object); type = type.BaseType)
                foreach (var f in type.GetFields(System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.DeclaredOnly))
                {
                    bool serialized = (f.IsPublic && !f.IsDefined(typeof(System.NonSerializedAttribute), false)) || f.IsDefined(typeof(SerializeField), false);
                    if (!serialized || f.IsInitOnly || f.IsStatic) continue;
                    try { f.SetValue(to, DeepCopy(f.GetValue(from), f.FieldType)); } catch (System.Exception) { }
                }
        }

        static object DeepCopy(object value, System.Type type)
        {
            if (value == null || value is Object || type.IsPrimitive || type.IsEnum || value is string) return value;
            if (type.IsArray)
            {
                var src = (System.Array)value;
                var dst = System.Array.CreateInstance(type.GetElementType(), src.Length);
                for (int i = 0; i < src.Length; i++) dst.SetValue(DeepCopy(src.GetValue(i), type.GetElementType()), i);
                return dst;
            }
            if (value is System.Collections.IList list && type.IsGenericType)
            {
                var dst = (System.Collections.IList)System.Activator.CreateInstance(type);
                var elem = type.GetGenericArguments()[0];
                foreach (var item in list) dst.Add(DeepCopy(item, elem));
                return dst;
            }
            if (!type.IsValueType && type.IsSerializable && type.GetConstructor(System.Type.EmptyTypes) != null)
            {
                var dst = System.Activator.CreateInstance(type);
                CopySerializedFields(value, dst);
                return dst;
            }
            return value;
        }
        static GameObject InstantiateGo(GameObject original, Vector3? p, Quaternion? r, Transform parent)
        {
            if (original == null) throw new System.ArgumentException("The object to instantiate is null.");
            Godot.Node clone;
            if (original.prefabPath != null)
            {
                var scene = Godot.ResourceLoader.Load<Godot.PackedScene>(original.prefabPath);
                if (scene == null) { Debug.LogError("Prefab could not be loaded: " + original.prefabPath); return null; }
                clone = scene.Instantiate();
            }
            else clone = original.node.Duplicate();
            clone.RemoveMeta("_unity_scripts_done");
            var holder = parent != null ? parent.gameObject.node : UnityRuntime.Tree.CurrentScene;
            holder.AddChild(clone);
            var go = GameObject.FromNode(clone);
            if (go.activeSelf == false && original.prefabPath == null) { }
            if (p.HasValue) go.transform.position = p.Value;
            if (r.HasValue) go.transform.rotation = r.Value;
            UnityScripts.FlushNow(); // Awake/OnEnable run inside Instantiate, like in Unity.
            return go;
        }
        public static implicit operator bool(Object o) => !ReferenceEquals(o, null) && o.IsAlive();
        internal virtual bool IsAlive() => true;

        // Unity's equality: a destroyed object equals null, so `if (instance != null)` is false for an object of a scene that was
        // unloaded (singletons rely on it).
        public static bool operator ==(Object a, Object b)
        {
            bool aNull = ReferenceEquals(a, null), bNull = ReferenceEquals(b, null);
            if (aNull && bNull) return true;
            if (bNull) return !a.IsAlive();
            if (aNull) return !b.IsAlive();
            return ReferenceEquals(a, b);
        }
        public static bool operator !=(Object a, Object b) => !(a == b);
        public override bool Equals(object other) => other is Object o ? this == o : ReferenceEquals(other, null) && !IsAlive();
        public override int GetHashCode() => System.Runtime.CompilerServices.RuntimeHelpers.GetHashCode(this);
    }

    public partial class GameObject : Object
    {
        // One GameObject wraps one Godot Node3D (3D scenes) or Node2D (imported 2D scenes, marked with the meta
        // "unity_go"). Several scripts on one Unity object live in UnityBehaviourHost child nodes and resolve back to
        // this GameObject.
        internal readonly Godot.Node node;
        internal Godot.Node3D node3 => node as Godot.Node3D;
        internal Godot.Node2D node2 => node as Godot.Node2D;
        internal bool is2D => node is Godot.Node2D;
        readonly List<Component> components = new List<Component>();
        static readonly Dictionary<Godot.Node, GameObject> registry = new Dictionary<Godot.Node, GameObject>();
        bool destroyed;

        GameObject(Godot.Node node) { this.node = node; name = node.Name; }

        // True for nodes that stand for a Unity GameObject (not for a sprite, collision shape or script host child).
        internal static bool IsGameObjectNode(Godot.Node n)
        {
            if (n is UnityBehaviourHost || n is Godot.VisibleOnScreenNotifier3D) return false;
            if (n is Godot.Node3D) return true;
            return (n is Godot.Node2D || n is Godot.Control || n is Godot.CanvasLayer) && n.HasMeta("unity_go");
        }

        // The game object a node belongs to (the node itself or the closest ancestor that is one).
        internal static GameObject OwnerOf(Godot.Node n)
        {
            for (; n != null; n = n.GetParent()) if (IsGameObjectNode(n)) return FromNode(n);
            return null;
        }

        // Set while an object is taken out of the tree only to be put back elsewhere (SetParent, DontDestroyOnLoad): it is not destroyed.
        internal static int moving;

        public static GameObject FromNode(Godot.Node node)
        {
            if (node == null || !(node is Godot.Node3D || node is Godot.Node2D || node is Godot.Control || node is Godot.CanvasLayer)) return null;
            if (!registry.TryGetValue(node, out var go))
            {
                go = new GameObject(node);
                registry[node] = go;
                node.TreeExited += () => { if (moving > 0) return; go.destroyed = true; registry.Remove(node); foreach (var c in go.components.ToArray()) if (c is MonoBehaviour mb) UnityRuntime.UnregisterBehaviour(mb); };
            }
            return go;
        }

        // A new GameObject is a Node3D; scripts of a 2D scene create sprites and bodies by instantiating prefabs.
        public GameObject(string name)
        {
            node = new Godot.Node3D { Name = name };
            this.name = name;
            registry[node] = this;
            // Added to the scene by the host at the end of the frame (see UnityRuntime.AddToScene).
            UnityRuntime.AddToScene(node);
        }

        internal override bool IsAlive() => prefabPath != null || (!destroyed && Godot.GodotObject.IsInstanceValid(node));

        public Transform transform => node is Godot.Control ? GetOrAddBuiltin<RectTransform>() : GetOrAddBuiltin<Transform>();
        bool Visible
        {
            get => node is Godot.Node3D n3 ? n3.Visible : node is Godot.CanvasLayer cl ? cl.Visible : ((Godot.CanvasItem)node).Visible;
            set { if (node is Godot.Node3D n3) n3.Visible = value; else if (node is Godot.CanvasLayer cl) cl.Visible = value; else ((Godot.CanvasItem)node).Visible = value; }
        }
        public bool activeSelf => Visible;
        public bool activeInHierarchy => node is Godot.Node3D n3 ? n3.IsVisibleInTree() : node is Godot.CanvasLayer cl ? cl.Visible : ((Godot.CanvasItem)node).IsVisibleInTree();
        public void SetActive(bool value) { if (UnityTrace.Active) UnityTrace.ActiveSet(this, value); Visible = value; node.ProcessMode = value ? Godot.Node.ProcessModeEnum.Inherit : Godot.Node.ProcessModeEnum.Disabled; if (node.HasMeta("unity_self_active")) { node.SetMeta("unity_self_active", value); Visible = value && AncestorsShown(node); } RefreshUiVisibility(node); }

        // Canvas layers and Controls below a 3D object do not follow the visibility of the objects above them (Godot only passes it
        // between canvas items), so the import keeps their own flag in "unity_self_active" and they are shown only while every object
        // above them is shown.
        static void RefreshUiVisibility(Godot.Node root)
        {
            foreach (var child in root.GetChildren())
            {
                bool layer = child is Godot.CanvasLayer;
                bool control = child is Godot.Control && !(root is Godot.CanvasItem) && !(root is Godot.CanvasLayer);
                if ((layer || control) && child.HasMeta("unity_self_active"))
                {
                    bool self = child.GetMeta("unity_self_active").AsBool();
                    bool shown = self && AncestorsShown(child);
                    if (child is Godot.CanvasLayer cl) cl.Visible = shown; else ((Godot.Control)child).Visible = shown;
                }
                RefreshUiVisibility(child);
            }
        }
        static bool AncestorsShown(Godot.Node n)
        {
            for (var a = n.GetParent(); a != null; a = a.GetParent())
            {
                if (a is Godot.Node3D n3 && !n3.Visible) return false;
                if (a is Godot.CanvasItem ci && !ci.Visible) return false;
                if (a is Godot.CanvasLayer cl && !cl.Visible) return false;
            }
            return true;
        }
        public string tag
        {
            get => node.HasMeta("unity_tag") ? (string)node.GetMeta("unity_tag") : "Untagged";
            set => node.SetMeta("unity_tag", value);
        }
        public int layer
        {
            get => node.HasMeta("unity_layer") ? (int)node.GetMeta("unity_layer") : 0;
            set { node.SetMeta("unity_layer", value); UnityLayers.Apply(node, value); }
        }
        public bool CompareTag(string t) => tag == t;

        // A uGUI script on an object that did not become a Control (its UI could not be converted): scripts get a RectTransform that
        // answers with defaults, instead of an InvalidCastException in Awake.
        internal RectTransform RectTransformOrDetached() => transform as RectTransform ?? GetOrAddBuiltin<RectTransform>();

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

        // Other assemblies of the compatibility layer (UI Toolkit, ...) add wrappers for their components here:
        // the factory returns a new component if the object's Godot nodes fit, else null. Register from a [ModuleInitializer].
        static readonly List<(Type type, Func<GameObject, Component> factory)> builtinFactories = new List<(Type, Func<GameObject, Component>)>();
        public static void RegisterBuiltin(Type componentType, Func<GameObject, Component> factory) { builtinFactories.Add((componentType, factory)); }
        public Godot.Node Node => node;

        // Wraps the matching Godot node for built-in Unity components on first access.
        // The Unity import records every component type of the object in meta "unity_builtin_components", also those that have no
        // Godot node of their own (an Animator without a controller, a collider without a shape): GetComponent hands out the
        // component, which answers with defaults, as in Unity where the component exists.
        Component CreateRecorded(Type t)
        {
            if (node == null || !node.HasMeta("unity_builtin_components")) return null;
            var names = node.GetMeta("unity_builtin_components").AsGodotArray();
            Type best = null;
            foreach (var n in names)
            {
                var type = typeof(Component).Assembly.GetType("UnityEngine." + n.AsString());
                if (type == null || type.IsAbstract || !t.IsAssignableFrom(type) || type.GetConstructor(Type.EmptyTypes) == null) continue;
                if (type == t) { best = type; break; }
                best ??= type;
            }
            if (best == null) return null;
            foreach (var existing in components) if (existing.GetType() == best) return existing;
            var created = (Component)Activator.CreateInstance(best);
            created.Attach(this);
            components.Add(created);
            return created;
        }

        Component CreateBuiltin(Type t)
        {
            Component c = CreateRecorded(t);
            if (c != null) return c;
            foreach (var (type, factory) in builtinFactories)
                if (t.IsAssignableFrom(type) && (c = factory(this)) != null) break;
            if (c != null) { c.Attach(this); components.Add(c); return c; }
            if (typeof(Rigidbody).IsAssignableFrom(t) && node is Godot.RigidBody3D) c = new Rigidbody();
            else if (typeof(Camera).IsAssignableFrom(t) && (node is Godot.Camera3D || HasChild<Godot.Camera3D>())) c = new Camera();
            else if (typeof(Collider).IsAssignableFrom(t) && HasChild<Godot.CollisionShape3D>()) c = new Collider();
            else if (typeof(Rigidbody2D).IsAssignableFrom(t) && node is Godot.RigidBody2D) c = new Rigidbody2D();
            else if (typeof(Collider2D).IsAssignableFrom(t) && is2D && HasChild<Godot.CollisionShape2D>()) c = NewCollider2D(t);
            else if (typeof(Animator).IsAssignableFrom(t) && HasChild<Godot.AnimationTree>()) c = new Animator();
            if (c == null) return null;
            c.Attach(this);
            components.Add(c);
            return c;
        }
        // The collider of the shape on the object: a circle for CircleShape2D and so on, never the base type for a derived request.
        Component NewCollider2D(Type t)
        {
            if (!t.IsAbstract && t != typeof(Collider2D) && t.GetConstructor(Type.EmptyTypes) != null) return (Component)Activator.CreateInstance(t);
            foreach (var ch in node.GetChildren())
                if (ch is Godot.CollisionShape2D cs)
                    return cs.Shape switch { Godot.CircleShape2D => new CircleCollider2D(), Godot.RectangleShape2D => new BoxCollider2D(), Godot.ConvexPolygonShape2D => new PolygonCollider2D(), Godot.ConcavePolygonShape2D => new PolygonCollider2D(), _ => new Collider2D() };
            return new Collider2D();
        }
        bool HasChild<N>() where N : Godot.Node { foreach (var ch in node.GetChildren()) if (ch is N) return true; return false; }
        internal void AttachBuiltin(Component c) { c.Attach(this); components.Add(c); }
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
        internal bool IsAliveForMessages => prefabPath == null && !destroyed && Godot.GodotObject.IsInstanceValid(node);
        internal IEnumerable<Component> AllComponents() => components.ToArray();

        // Non-generic GetComponent for field injection and Instantiate(component).
        internal object GetComponentOfType(Type t)
        {
            if (t == typeof(GameObject)) return this;
            if (t == typeof(Transform)) return transform;
            foreach (var c in components) if (t.IsInstanceOfType(c)) return c;
            return CreateBuiltin(t);
        }

        // A prefab asset: not in any scene; Instantiate() loads and adds it.
        internal string prefabPath;
        internal static GameObject Prefab(string path) => new GameObject(path, true);
        GameObject(string prefab, bool isPrefab) { prefabPath = prefab; name = System.IO.Path.GetFileNameWithoutExtension(prefab); }

        internal void DestroyComponent(Component c, float delay)
        {
            UnityRuntime.After(delay, () =>
            {
                components.Remove(c);
                c.removed = true;
                if (c is MonoBehaviour mb) UnityRuntime.UnregisterBehaviour(mb);
            });
        }
        internal void DestroyInternal(float delay)
        {
            UnityRuntime.After(delay, () => { if (IsAlive()) node.QueueFree(); });
        }

        public static GameObject Find(string name)
        {
            foreach (var root in UnityRuntime.SearchRoots())
            {
                var hit = root.Name == name && IsGameObjectNode(root) ? root : root.FindChild(name, true, false);
                if (hit != null) return FromNode(hit);
            }
            return null;
        }
        public static GameObject FindGameObjectWithTag(string tag) => FindWithTag(tag);
        public static GameObject FindWithTag(string tag)
        {
            foreach (var root in UnityRuntime.SearchRoots())
            {
                if (IsGameObjectNode(root) && root.HasMeta("unity_tag") && (string)root.GetMeta("unity_tag") == tag) return FromNode(root);
                foreach (var n in root.FindChildren("*", "", true, false))
                    if (IsGameObjectNode(n) && n.HasMeta("unity_tag") && (string)n.GetMeta("unity_tag") == tag) return FromNode(n);
            }
            return null;
        }
    }
}
