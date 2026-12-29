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
                    var r = Godot.ResourceLoader.Load<Godot.PanelSettings>(path);
                    return r == null ? null : new PanelSettings(r);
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

        public VisualElement visualTree => VisualElement.Wrap(node.GetRootVisualElement());
        public VisualElement rootVisualElement => visualTree;
        public VisualTreeAsset uxml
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

        // Callbacks that scripts register to rebuild their bindings when the UI is reloaded (Unity does this when the UXML or
        // the panel settings change). Here the UI is never reloaded behind the script's back, so they are only stored.
        readonly System.Collections.Generic.List<Delegate> reloadCallbacks = new System.Collections.Generic.List<Delegate>();
        public void RegisterUIReloadCallback(Action callback) { if (callback != null) reloadCallbacks.Add(callback); }
        public void RegisterUIReloadCallback(Action<PanelRenderer> callback) { if (callback != null) reloadCallbacks.Add(callback); }
        public void RegisterUIReloadCallback(Action<PanelRenderer, VisualElement> callback) { if (callback != null) reloadCallbacks.Add(callback); }
        public void UnregisterUIReloadCallback(Action callback) { reloadCallbacks.Remove(callback); }
        public void UnregisterUIReloadCallback(Action<PanelRenderer> callback) { reloadCallbacks.Remove(callback); }
        public void UnregisterUIReloadCallback(Action<PanelRenderer, VisualElement> callback) { reloadCallbacks.Remove(callback); }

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
