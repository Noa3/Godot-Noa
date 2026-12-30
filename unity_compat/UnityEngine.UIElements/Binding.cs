namespace UnityEngine.UIElements
{
    public enum BindingMode { TwoWay, ToTarget, ToSource, ToTargetOnce }
    public enum BindingUpdateTrigger { OnSourceChanged, WhenDirty, EveryUpdate }

    // Path inside a data source: "name", "player.items[2].name".
    public struct PropertyPath
    {
        readonly string path;
        public PropertyPath(string path) { this.path = path ?? ""; }
        public bool IsEmpty => string.IsNullOrEmpty(path);
        public static implicit operator PropertyPath(string path) => new PropertyPath(path);
        public override string ToString() => path ?? "";
    }

    public abstract class Binding
    {
        public BindingUpdateTrigger updateTrigger { get; set; }
    }

    // Connects a property of an element to a path of the element's data source. Changes are noticed once per frame,
    // so updateTrigger does not change how often it is checked. A data source set on the binding itself is not supported:
    // set it on the element or a parent.
    public class DataBinding : Binding
    {
        public PropertyPath dataSourcePath { get; set; }
        public BindingMode bindingMode { get; set; }
        public object dataSource { get; set; }
    }
}
