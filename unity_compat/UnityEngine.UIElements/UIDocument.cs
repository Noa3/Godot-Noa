using System;
using System.Runtime.CompilerServices;

namespace UnityEngine.UIElements
{
    public class StyleSheet
    {
        internal Godot.StyleSheet resource;
        internal StyleSheet(Godot.StyleSheet resource) { this.resource = resource; }
        public static StyleSheet Load(string resPath) { var r = Godot.ResourceLoader.Load<Godot.StyleSheet>(resPath); return r == null ? null : new StyleSheet(r); }
    }

    public class VisualTreeAsset
    {
        internal Godot.VisualTreeAsset resource;
        internal VisualTreeAsset(Godot.VisualTreeAsset resource) { this.resource = resource; }
        public static VisualTreeAsset Load(string resPath) { var r = Godot.ResourceLoader.Load<Godot.VisualTreeAsset>(resPath); return r == null ? null : new VisualTreeAsset(r); }
        public string name => resource.ResourcePath;

        // A new tree of elements, wrapped in a TemplateContainer.
        public TemplateContainer Instantiate() => (TemplateContainer)VisualElement.Wrap(resource.Instantiate());
        // Adds the elements of the file to target; returns target.
        public TemplateContainer CloneTree(VisualElement target)
        {
            var tree = Instantiate();
            foreach (var child in tree.Children()) target.Add(child);
            return tree;
        }
        public TemplateContainer CloneTree() => Instantiate();
    }

    public enum PanelScaleMode { ConstantPixelSize, ConstantPhysicalSize, ScaleWithScreenSize }
    public enum PanelScreenMatchMode { MatchWidthOrHeight, Shrink, Expand }

    public class PanelSettings
    {
        internal Godot.PanelSettings resource;
        internal PanelSettings(Godot.PanelSettings resource) { this.resource = resource; }
        public PanelScaleMode scaleMode { get => (PanelScaleMode)(resource.ScaleMode == Godot.PanelSettings.ScaleModeEnum.WithScreenSize ? 2 : 0); set => resource.ScaleMode = value == PanelScaleMode.ScaleWithScreenSize ? Godot.PanelSettings.ScaleModeEnum.WithScreenSize : Godot.PanelSettings.ScaleModeEnum.ConstantPixelSize; }
        public float scale { get => resource.Scale; set => resource.Scale = value; }
        public Vector2 referenceResolution { get => new Vector2(resource.ReferenceResolution.X, resource.ReferenceResolution.Y); set => resource.ReferenceResolution = new Godot.Vector2I((int)value.x, (int)value.y); }
        public float match { get => resource.Match; set => resource.Match = value; }
        public PanelScreenMatchMode screenMatchMode { get => (PanelScreenMatchMode)(int)resource.ScreenMatchMode; set => resource.ScreenMatchMode = (Godot.PanelSettings.ScreenMatchModeEnum)(int)value; }
    }

    // The UIDocument component: wraps the Godot UIDocument node that the Unity import creates below the object's node.
    public class UIDocument : Component
    {
        Godot.UIDocument node;
        internal UIDocument(Godot.UIDocument node) { this.node = node; }
        // AddComponent<UIDocument>(): the native node is made when the component is attached to its object.
        public UIDocument() { }
        protected override void OnAttached()
        {
            if (node != null) return;
            node = new Godot.UIDocument { Name = "UIDocument" };
            gameObject.Node.AddChild(node);
        }

        public VisualElement rootVisualElement => VisualElement.Wrap(node.GetRootVisualElement());
        public VisualTreeAsset visualTreeAsset
        {
            get { var r = node.VisualTreeAsset; return r == null ? null : new VisualTreeAsset(r); }
            set { node.VisualTreeAsset = value?.resource; }
        }
        public PanelSettings panelSettings
        {
            get { var r = node.PanelSettings; return r == null ? null : new PanelSettings(r); }
            set { node.PanelSettings = value?.resource; }
        }
        public int sortingOrder { get => node.SortingOrder; set => node.SortingOrder = value; }
        public bool enabled { get => node.Visible; set => node.Visible = value; }
        // The object bindings in this document read from and write to (Unity 6: set it on rootVisualElement.dataSource).
        public object dataSource { get => rootVisualElement?.dataSource; set { if (rootVisualElement != null) rootVisualElement.dataSource = value; } }

        // The UIDocument component of a game object is found by its child node.
        [ModuleInitializer]
        internal static void RegisterWithGameObject()
        {
            UnityScripts.AssetResolvers.Add((path, type) =>
            {
                if (type == typeof(VisualTreeAsset)) return VisualTreeAsset.Load(path);
                if (type == typeof(StyleSheet)) return StyleSheet.Load(path);
                if (type == typeof(PanelSettings))
                {
                    // A PanelSettings asset that was imported as a plain resource (its values are in the documents that use it)
                    // still gives a usable object, with the defaults.
                    var loaded = Godot.ResourceLoader.Exists(path) ? Godot.ResourceLoader.Load(path) : null;
                    if (loaded == null) return null;
                    return new PanelSettings(loaded as Godot.PanelSettings ?? new Godot.PanelSettings());
                }
                return null;
            });
            GameObject.RegisterBuiltin(typeof(UIDocument), go =>
            {
                foreach (var child in go.Node.GetChildren()) if (child is Godot.UIDocument doc) return new UIDocument(doc);
                return null;
            });
        }
    }
    // Unity 6.3 renders a UXML tree on a game object through PanelRenderer. Here it is the same native UIDocument node as
    // UIDocument uses, so scripts written for either find their tree.
    public class PanelRenderer : Component
    {
        Godot.UIDocument node;
        internal PanelRenderer(Godot.UIDocument node) { this.node = node; }
        public PanelRenderer() { }
        protected override void OnAttached()
        {
            if (node != null) return;
            node = new Godot.UIDocument { Name = "PanelRenderer" };
            gameObject.Node.AddChild(node);
        }

        public VisualElement visualTree => VisualElement.Wrap(node.GetRootVisualElement());
        public VisualElement rootVisualElement => visualTree;
        public VisualTreeAsset uxml
        {
            get { var r = node.VisualTreeAsset; return r == null ? null : new VisualTreeAsset(r); }
            set { node.VisualTreeAsset = value?.resource; var st = Reload; st.version++; RaiseReload(st); }
        }
        public PanelSettings panelSettings
        {
            get { var r = node.PanelSettings; return r == null ? null : new PanelSettings(r); }
            set { node.PanelSettings = value?.resource; }
        }
        public int sortingOrder { get => node.SortingOrder; set => node.SortingOrder = value; }
        public bool enabled { get => node.Visible; set => node.Visible = value; }

        public delegate void UIReloadCallback(PanelRenderer panelRenderer, VisualElement rootElement);
        public delegate void VersionedUIReloadCallback(PanelRenderer panelRenderer, VisualElement rootElement, int version);

        // The callbacks live with the native node: scripts get a new PanelRenderer wrapper on every GetComponent call.
        // Unity calls a registered callback at once when the root element already exists, and again on every reload; a
        // reload raises the version, a disabled and enabled panel keeps it.
        sealed class ReloadState
        {
            public int version = 1;
            public readonly System.Collections.Generic.List<(Delegate original, VersionedUIReloadCallback call)> callbacks = new System.Collections.Generic.List<(Delegate, VersionedUIReloadCallback)>();
            public bool hooked;
        }
        static readonly System.Runtime.CompilerServices.ConditionalWeakTable<Godot.UIDocument, ReloadState> reloadStates = new System.Runtime.CompilerServices.ConditionalWeakTable<Godot.UIDocument, ReloadState>();
        ReloadState Reload => reloadStates.GetOrCreateValue(node);

        void RaiseReload(ReloadState st)
        {
            if (!Godot.GodotObject.IsInstanceValid(node) || node.GetRootVisualElement() == null) return;
            foreach (var cb in st.callbacks.ToArray()) cb.call(this, visualTree, st.version);
        }

        public void RegisterUIReloadCallback(VersionedUIReloadCallback callback) { Add(callback, callback); }
        public void RegisterUIReloadCallback(UIReloadCallback callback) { Add(callback, (pr, root, v) => callback(pr, root)); }
        public void UnregisterUIReloadCallback(VersionedUIReloadCallback callback) { Remove(callback); }
        public void UnregisterUIReloadCallback(UIReloadCallback callback) { Remove(callback); }

        void Add(Delegate original, VersionedUIReloadCallback call)
        {
            if (call == null) return;
            var st = Reload;
            st.callbacks.Add((original, call));
            if (!st.hooked)
            {
                st.hooked = true;
                // A panel that is shown again runs the callbacks again with the same version.
                node.VisibilityChanged += () => { if (node.Visible) RaiseReload(st); };
            }
            if (node.GetRootVisualElement() != null) call(this, visualTree, st.version);
            else WaitForRoot(st);
        }

        // A script that registers before the tree exists is called as soon as it does (Unity calls it when the panel is loaded).
        void WaitForRoot(ReloadState st)
        {
            var tree = Godot.Engine.GetMainLoop() as Godot.SceneTree;
            if (tree == null) return;
            int frames = 0;
            Action tick = null;
            tick = () =>
            {
                if (!Godot.GodotObject.IsInstanceValid(node) || ++frames > 1200) { tree.ProcessFrame -= tick; return; }
                if (node.GetRootVisualElement() == null) return;
                tree.ProcessFrame -= tick;
                RaiseReload(st);
            };
            tree.ProcessFrame += tick;
        }

        void Remove(Delegate original) { Reload.callbacks.RemoveAll(c => c.original == original); }

        [ModuleInitializer]
        internal static void RegisterWithGameObject()
        {
            GameObject.RegisterBuiltin(typeof(PanelRenderer), go =>
            {
                foreach (var child in go.Node.GetChildren()) if (child is Godot.UIDocument doc) return new PanelRenderer(doc);
                return null;
            });
        }
    }
}
