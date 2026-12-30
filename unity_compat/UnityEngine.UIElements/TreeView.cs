using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine.UIElements
{
    // One node of a TreeView: an id, the data the script wants back in bindItem, and the children.
    public readonly struct TreeViewItemData<T>
    {
        public int id { get; }
        public T data { get; }
        public IEnumerable<TreeViewItemData<T>> children { get; }
        public bool hasChildren => children != null && children.Any();
        public TreeViewItemData(int id, T data, List<TreeViewItemData<T>> children = null) { this.id = id; this.data = data; this.children = children; }
    }

    public struct TreeViewExpansionChangedArgs
    {
        public int id;
        public bool isExpanded;
        public bool isAppliedToAllChildren;
    }

    // Expandable rows over the Godot TreeView (a virtualized ListView). The data stays in C#: Godot only knows the ids.
    public class TreeView : VisualElement
    {
        Godot.TreeView tree => (Godot.TreeView)control;
        readonly Dictionary<int, object> dataById = new Dictionary<int, object>();
        Func<VisualElement> makeItemFunc;
        Action<VisualElement, int> bindItemFunc, unbindItemFunc;
        bool eventsHooked;

        public TreeView() : base(new Godot.TreeView(), "TreeView") { }
        internal TreeView(Godot.Control c) : base(c, null) { }

        public Func<VisualElement> makeItem
        {
            get => makeItemFunc;
            set { makeItemFunc = value; tree.SetMakeItem(value == null ? default : Godot.Callable.From(() => (Godot.Control)value().control)); }
        }
        public Action<VisualElement, int> bindItem
        {
            get => bindItemFunc;
            set { bindItemFunc = value; tree.SetBindItem(value == null ? default : Godot.Callable.From<Godot.Control, long>((c, i) => value(Wrap(c), (int)i))); }
        }
        public Action<VisualElement, int> unbindItem
        {
            get => unbindItemFunc;
            set { unbindItemFunc = value; tree.SetUnbindItem(value == null ? default : Godot.Callable.From<Godot.Control, long>((c, i) => value(Wrap(c), (int)i))); }
        }
        public float fixedItemHeight { get => tree.GetFixedItemHeight(); set => tree.SetFixedItemHeight(value); }
        public SelectionType selectionType
        {
            get => (SelectionType)(int)tree.GetSelectionType();
            set => tree.SetSelectionType((Godot.ListView.SelectionTypeEnum)(int)value);
        }
        public AlternatingRowBackground showAlternatingRowBackgrounds
        {
            get => tree.GetShowAlternatingRowBackgrounds() ? AlternatingRowBackground.ContentOnly : AlternatingRowBackground.None;
            set => tree.SetShowAlternatingRowBackgrounds(value != AlternatingRowBackground.None);
        }
        public CollectionVirtualizationMethod virtualizationMethod { get; set; }

        public void SetRootItems<T>(IList<TreeViewItemData<T>> rootItems)
        {
            dataById.Clear();
            var roots = new Godot.Collections.Array();
            if (rootItems != null) foreach (var item in rootItems) roots.Add(ToGodot(item));
            tree.SetRootItems(roots);
        }

        Godot.Collections.Dictionary ToGodot<T>(TreeViewItemData<T> item)
        {
            dataById[item.id] = item.data;
            var d = new Godot.Collections.Dictionary { ["id"] = item.id, ["data"] = item.data?.ToString() ?? "" };
            if (item.hasChildren)
            {
                var kids = new Godot.Collections.Array();
                foreach (var child in item.children) kids.Add(ToGodot(child));
                d["children"] = kids;
            }
            return d;
        }

        // Rows are numbered from the top of what is visible; ids are the ones given in the TreeViewItemData.
        public int GetIdForIndex(int index) => tree.GetIdForIndex(index);
        public int GetParentIdForIndex(int index) => tree.GetParentId(tree.GetIdForIndex(index));
        public T GetItemDataForIndex<T>(int index) => GetItemDataForId<T>(tree.GetIdForIndex(index));
        public T GetItemDataForId<T>(int id) => dataById.TryGetValue(id, out var o) && o is T t ? t : default;
        public int GetTreeCount() => dataById.Count;
        public bool HasChildren(int id) => tree.HasChildren(id);

        public void ExpandItem(int id, bool shouldExpandAllChildren = false) => tree.ExpandItem(id, true);
        public void CollapseItem(int id, bool shouldCollapseAllChildren = false) => tree.CollapseItem(id);
        public void ExpandAll() => tree.ExpandAll();
        public void CollapseAll() => tree.CollapseAll();
        public bool IsExpanded(int id) => tree.IsExpanded(id);

        public int selectedIndex { get => tree.GetSelectedIndex(); set => tree.SetSelectedIndex(value); }
        public IEnumerable<int> selectedIndices => tree.GetSelectedIndices();
        public IEnumerable<int> selectedIds => tree.GetSelectedIndices().Select(i => tree.GetIdForIndex(i));
        public void SetSelection(int index) => tree.SetSelectedIndex(index);
        public void SetSelectionById(int id) => tree.SetSelectedId(id);
        public void ClearSelection() => tree.ClearSelection();
        public void ScrollToItem(int index) => tree.ScrollToItem(index);
        public void ScrollToItemById(int id) { var i = tree.GetIndexForId(id); if (i >= 0) tree.ScrollToItem(i); }
        public void Rebuild() => tree.Rebuild();
        public void RefreshItems() => tree.RefreshItems();

        Action<IEnumerable<object>> selectionChangedAction, itemsChosenAction;
        Action<TreeViewExpansionChangedArgs> expandedAction;
        public event Action<IEnumerable<object>> selectionChanged { add { selectionChangedAction += value; HookEvents(); } remove { selectionChangedAction -= value; } }
        public event Action<IEnumerable<object>> itemsChosen { add { itemsChosenAction += value; HookEvents(); } remove { itemsChosenAction -= value; } }
        public event Action<TreeViewExpansionChangedArgs> itemExpandedChanged { add { expandedAction += value; HookEvents(); } remove { expandedAction -= value; } }

        object DataAt(int index) { int id = tree.GetIdForIndex(index); return dataById.TryGetValue(id, out var o) ? o : null; }

        void HookEvents()
        {
            if (eventsHooked) return;
            eventsHooked = true;
            tree.SelectionChanged += indices => selectionChangedAction?.Invoke(indices.Select(i => DataAt(i)).ToList());
            tree.ItemChosen += i => itemsChosenAction?.Invoke(new List<object> { DataAt((int)i) });
            tree.ItemExpandedChanged += (id, expanded) => expandedAction?.Invoke(new TreeViewExpansionChangedArgs { id = (int)id, isExpanded = expanded });
        }
    }
}
