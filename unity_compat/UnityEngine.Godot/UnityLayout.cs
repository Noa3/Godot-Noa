using System;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine
{
    public class RectOffset
    {
        public int left, right, top, bottom;
        public RectOffset() { }
        public RectOffset(int left, int right, int top, int bottom) { this.left = left; this.right = right; this.top = top; this.bottom = bottom; }
        public int horizontal => left + right;
        public int vertical => top + bottom;
    }
}

namespace UnityEngine.UI
{
    public enum FitMode { Unconstrained, MinSize, PreferredSize }

    // Layout settings of an imported object, read from the meta "unity_ui". The values are live: scripts may change them.
    public abstract class LayoutBase : Behaviour { }

    public abstract class LayoutGroup : LayoutBase
    {
        public RectOffset padding = new RectOffset();
        public TextAnchor childAlignment;
        public bool reverseArrangement;
        internal bool isVertical, isGrid;
        public virtual void SetLayoutDirty() { }
    }

    public abstract class HorizontalOrVerticalLayoutGroup : LayoutGroup
    {
        public float spacing;
        public bool childControlWidth = true, childControlHeight = true, childForceExpandWidth = true, childForceExpandHeight = true;
        public bool childScaleWidth, childScaleHeight;
    }
    public class HorizontalLayoutGroup : HorizontalOrVerticalLayoutGroup { }
    public class VerticalLayoutGroup : HorizontalOrVerticalLayoutGroup { public VerticalLayoutGroup() { isVertical = true; } }

    public class GridLayoutGroup : LayoutGroup
    {
        public enum Corner { UpperLeft, UpperRight, LowerLeft, LowerRight }
        public enum Axis { Horizontal, Vertical }
        public enum Constraint { Flexible, FixedColumnCount, FixedRowCount }
        public Vector2 cellSize = new Vector2(100, 100);
        public Vector2 spacing;
        public Corner startCorner;
        public Axis startAxis;
        public Constraint constraint;
        public int constraintCount = 2;
        public GridLayoutGroup() { isGrid = true; }
    }

    public class ContentSizeFitter : LayoutBase
    {
        public FitMode horizontalFit, verticalFit;
    }

    public class LayoutElement : LayoutBase
    {
        public bool ignoreLayout;
        public float minWidth = -1, minHeight = -1, preferredWidth = -1, preferredHeight = -1, flexibleWidth = -1, flexibleHeight = -1;
        public int layoutPriority = 1;
    }

    public static class LayoutRebuilder
    {
        public static void ForceRebuildLayoutImmediate(RectTransform rect) => UnityLayoutEngine.RebuildFrom(rect.gameObject.node, true);
        public static void MarkLayoutForRebuild(RectTransform rect) => UnityLayoutEngine.RebuildFrom(rect.gameObject.node, false);
    }

    public static class LayoutUtility
    {
        public static float GetPreferredWidth(RectTransform r) => UnityLayoutEngine.Sizes(r.gameObject.node, 0).pref;
        public static float GetPreferredHeight(RectTransform r) => UnityLayoutEngine.Sizes(r.gameObject.node, 1).pref;
        public static float GetMinWidth(RectTransform r) => UnityLayoutEngine.Sizes(r.gameObject.node, 0).min;
        public static float GetMinHeight(RectTransform r) => UnityLayoutEngine.Sizes(r.gameObject.node, 1).min;
    }
}

namespace UnityEngine
{
    using UnityEngine.UI;

    // Auto Layout as documented for uGUI: minimum, preferred and flexible sizes bottom-up, then the rects top-down,
    // first along x, then along y. Nodes are the Godot Controls of imported uGUI objects.
    internal static class UnityLayoutEngine
    {
        const string GroupKey = "_unity_layout_group";
        static readonly List<Godot.Control> nodes = new List<Godot.Control>();
        static readonly Dictionary<Godot.Control, long> signatures = new Dictionary<Godot.Control, long>();

        internal struct SizeInfo { public float min, pref, flex; }

        // Called for every imported node with layout settings (UnityUI.Wire).
        internal static void Register(Godot.Control node)
        {
            if (nodes.Contains(node)) return;
            nodes.Add(node);
            node.TreeExited += () => { nodes.Remove(node); signatures.Remove(node); };
        }

        static Godot.Collections.Dictionary Ui(Godot.Node n) => n.HasMeta("unity_ui") ? (Godot.Collections.Dictionary)n.GetMeta("unity_ui") : null;
        static bool Has(Godot.Node n, string key) { var u = Ui(n); return u != null && u.ContainsKey(key); }
        static Godot.Collections.Dictionary Part(Godot.Node n, string key) => Ui(n)[key].AsGodotDictionary();

        static LayoutGroup GroupOf(Godot.Control n)
        {
            var go = GameObject.FromNode(n);
            if (go == null || !Has(n, "Layout")) return null;
            var g = go.GetComponentOfType(typeof(LayoutGroup)) as LayoutGroup;
            if (g != null) return g;
            // Created from the imported data on first use.
            var info = Part(n, "Layout");
            string type = (string)info["type"];
            LayoutGroup created = type == "Grid" ? new GridLayoutGroup() : type == "Horizontal" ? (LayoutGroup)new HorizontalLayoutGroup() : new VerticalLayoutGroup();
            Fill(created, info);
            go.AttachBuiltin(created);
            return created;
        }

        static float F(Godot.Collections.Dictionary d, string k, float def = 0f) => d.ContainsKey(k) ? System.Convert.ToSingle(d[k].Obj) : def;
        static bool B(Godot.Collections.Dictionary d, string k, bool def = false) => d.ContainsKey(k) ? System.Convert.ToBoolean(d[k].Obj) : def;

        static void Fill(LayoutGroup g, Godot.Collections.Dictionary i)
        {
            var p = i["padding"].AsGodotDictionary();
            g.padding = new RectOffset((int)F(p, "m_Left"), (int)F(p, "m_Right"), (int)F(p, "m_Top"), (int)F(p, "m_Bottom"));
            g.childAlignment = (TextAnchor)(int)F(i, "alignment");
            g.reverseArrangement = B(i, "reverse");
            g.enabled = B(i, "enabled", true);
            if (g is HorizontalOrVerticalLayoutGroup h)
            {
                h.spacing = F(i, "spacing");
                h.childControlWidth = B(i, "control_w", true); h.childControlHeight = B(i, "control_h", true);
                h.childForceExpandWidth = B(i, "expand_w", true); h.childForceExpandHeight = B(i, "expand_h", true);
                h.childScaleWidth = B(i, "scale_w"); h.childScaleHeight = B(i, "scale_h");
            }
            else if (g is GridLayoutGroup gr)
            {
                gr.cellSize = Vec(i["cell_size"]); gr.spacing = Vec(i["grid_spacing"]);
                gr.startCorner = (GridLayoutGroup.Corner)(int)F(i, "start_corner"); gr.startAxis = (GridLayoutGroup.Axis)(int)F(i, "start_axis");
                gr.constraint = (GridLayoutGroup.Constraint)(int)F(i, "constraint"); gr.constraintCount = (int)F(i, "constraint_count", 2);
            }
        }
        static Vector2 Vec(Godot.Variant v) { var g = v.AsVector2(); return new Vector2(g.X, g.Y); }

        static ContentSizeFitter FitterOf(Godot.Control n)
        {
            var go = GameObject.FromNode(n);
            if (go == null || !Has(n, "Fitter")) return null;
            var f = go.GetComponentOfType(typeof(ContentSizeFitter)) as ContentSizeFitter;
            if (f != null) return f;
            var i = Part(n, "Fitter");
            f = new ContentSizeFitter { horizontalFit = (FitMode)(int)F(i, "horizontal"), verticalFit = (FitMode)(int)F(i, "vertical"), enabled = B(i, "enabled", true) };
            go.AttachBuiltin(f);
            return f;
        }

        static LayoutElement ElementOf(Godot.Control n)
        {
            var go = GameObject.FromNode(n);
            if (go == null || !Has(n, "LayoutElement")) return null;
            var e = go.GetComponentOfType(typeof(LayoutElement)) as LayoutElement;
            if (e != null) return e;
            var i = Part(n, "LayoutElement");
            e = new LayoutElement
            {
                minWidth = F(i, "MinWidth", -1), minHeight = F(i, "MinHeight", -1), preferredWidth = F(i, "PreferredWidth", -1), preferredHeight = F(i, "PreferredHeight", -1),
                flexibleWidth = F(i, "FlexibleWidth", -1), flexibleHeight = F(i, "FlexibleHeight", -1), ignoreLayout = B(i, "ignore"), enabled = B(i, "enabled", true),
            };
            go.AttachBuiltin(e);
            return e;
        }

        // Children that take part in the layout of their parent group.
        static List<Godot.Control> LayoutChildren(Godot.Control group)
        {
            var list = new List<Godot.Control>();
            foreach (var c in group.GetChildren())
            {
                if (!(c is Godot.Control ctl) || !ctl.Visible || !GameObject.IsGameObjectNode(ctl)) continue;
                var e = ElementOf(ctl);
                if (e != null && e.enabled && e.ignoreLayout) continue;
                list.Add(ctl);
            }
            return list;
        }

        // Sizes of a node along an axis (0 = x, 1 = y) that its parent group works with.
        internal static SizeInfo Sizes(Godot.Node node, int axis)
        {
            var c = (Godot.Control)node;
            var res = new SizeInfo();
            var group = GroupOf(c);
            if (group != null && group.enabled) res = Totals(c, group, axis);
            else res.pref = Intrinsic(c, axis);
            var e = ElementOf(c);
            if (e != null && e.enabled)
            {
                float min = axis == 0 ? e.minWidth : e.minHeight, pref = axis == 0 ? e.preferredWidth : e.preferredHeight, flex = axis == 0 ? e.flexibleWidth : e.flexibleHeight;
                if (min >= 0) res.min = min;
                if (pref >= 0) res.pref = pref;
                if (flex >= 0) res.flex = flex;
            }
            res.pref = Math.Max(res.min, res.pref);
            return res;
        }

        // What an object wants without a layout group: its text or picture.
        static float Intrinsic(Godot.Control c, int axis)
        {
            if (c is Godot.Label l && l.Text.Length > 0)
            {
                var font = l.GetThemeFont("font"); int size = l.GetThemeFontSize("font_size");
                if (axis == 0) return font.GetStringSize(l.Text, Godot.HorizontalAlignment.Left, -1, size).X;
                float width = l.AutowrapMode == Godot.TextServer.AutowrapMode.Off ? -1 : Math.Max(1, c.Size.X);
                return font.GetMultilineStringSize(l.Text, Godot.HorizontalAlignment.Left, width, size).Y;
            }
            if (c is Godot.TextureRect tr && tr.Texture != null) return axis == 0 ? tr.Texture.GetWidth() : tr.Texture.GetHeight();
            if (c is Godot.Button b && b.Text.Length > 0) return axis == 0 ? b.GetCombinedMinimumSize().X : b.GetCombinedMinimumSize().Y;
            return 0f;
        }

        static float AlignAlong(LayoutGroup g, int axis)
        {
            int a = (int)g.childAlignment;
            return axis == 0 ? (a % 3) * 0.5f : (a / 3) * 0.5f;
        }

        // Unity: minimum, preferred and flexible size of the whole group along one axis.
        static SizeInfo Totals(Godot.Control c, LayoutGroup g, int axis)
        {
            var kids = LayoutChildren(c);
            float padStart = axis == 0 ? g.padding.left : g.padding.top, padEnd = axis == 0 ? g.padding.right : g.padding.bottom;
            float combined = padStart + padEnd;
            var r = new SizeInfo { min = combined, pref = combined };
            if (g is GridLayoutGroup grid)
            {
                int count = kids.Count, cols, rows;
                Grid(grid, count, c.Size, out cols, out rows);
                if (axis == 0)
                {
                    int minCols = grid.constraint == GridLayoutGroup.Constraint.FixedColumnCount ? grid.constraintCount : grid.constraint == GridLayoutGroup.Constraint.FixedRowCount ? (int)Math.Ceiling(count / (float)Math.Max(1, grid.constraintCount)) : 1;
                    int prefCols = minCols;
                    if (grid.constraint == GridLayoutGroup.Constraint.Flexible) prefCols = (int)Math.Ceiling(Math.Sqrt(count));
                    r.min = combined + (grid.cellSize.x + grid.spacing.x) * minCols - grid.spacing.x;
                    r.pref = combined + (grid.cellSize.x + grid.spacing.x) * prefCols - grid.spacing.x;
                }
                else
                {
                    int rowsNeeded = grid.constraint == GridLayoutGroup.Constraint.FixedRowCount ? grid.constraintCount : grid.constraint == GridLayoutGroup.Constraint.FixedColumnCount ? (int)Math.Ceiling(count / (float)Math.Max(1, grid.constraintCount)) : rows;
                    r.min = r.pref = combined + (grid.cellSize.y + grid.spacing.y) * rowsNeeded - grid.spacing.y;
                }
                return r;
            }
            var hv = (HorizontalOrVerticalLayoutGroup)g;
            bool alongOther = (axis == 1) != g.isVertical; // x of a horizontal group runs along the layout, y of it across.
            bool along = !alongOther;
            bool control = axis == 0 ? hv.childControlWidth : hv.childControlHeight;
            bool expand = axis == 0 ? hv.childForceExpandWidth : hv.childForceExpandHeight;
            bool scale = axis == 0 ? hv.childScaleWidth : hv.childScaleHeight;
            foreach (var k in kids)
            {
                var s = ChildSizes(k, axis, control, expand);
                if (scale) { float sc = axis == 0 ? k.Scale.X : k.Scale.Y; s.min *= sc; s.pref *= sc; }
                if (along)
                {
                    r.min += s.min + hv.spacing; r.pref += s.pref + hv.spacing; r.flex += s.flex;
                }
                else
                {
                    r.min = Math.Max(s.min + combined, r.min); r.pref = Math.Max(s.pref + combined, r.pref); r.flex = Math.Max(s.flex, r.flex);
                }
            }
            if (along && kids.Count > 0) { r.min -= hv.spacing; r.pref -= hv.spacing; }
            r.pref = Math.Max(r.min, r.pref);
            return r;
        }

        static SizeInfo ChildSizes(Godot.Control child, int axis, bool control, bool expand)
        {
            SizeInfo s;
            if (!control)
            {
                float size = axis == 0 ? child.OffsetRight - child.OffsetLeft : child.OffsetBottom - child.OffsetTop; // sizeDelta
                s = new SizeInfo { min = size, pref = size, flex = 0 };
            }
            else s = Sizes(child, axis);
            if (expand) s.flex = Math.Max(s.flex, 1);
            return s;
        }

        static void Grid(GridLayoutGroup g, int count, Godot.Vector2 size, out int cols, out int rows)
        {
            float w = size.X - g.padding.horizontal, h = size.Y - g.padding.vertical;
            if (g.constraint == GridLayoutGroup.Constraint.FixedColumnCount) cols = g.constraintCount;
            else if (g.constraint == GridLayoutGroup.Constraint.FixedRowCount) cols = (int)Math.Ceiling(count / (float)Math.Max(1, g.constraintCount));
            else if (g.startAxis == GridLayoutGroup.Axis.Horizontal) cols = Math.Max(1, (int)((w + g.spacing.x + 0.001f) / (g.cellSize.x + g.spacing.x)));
            else cols = (int)Math.Ceiling(count / (float)Math.Max(1, Math.Max(1, (int)((h + g.spacing.y + 0.001f) / (g.cellSize.y + g.spacing.y)))));
            if (g.constraint == GridLayoutGroup.Constraint.FixedRowCount) rows = g.constraintCount;
            else if (g.constraint == GridLayoutGroup.Constraint.FixedColumnCount) rows = (int)Math.Ceiling(count / (float)Math.Max(1, cols));
            else if (g.startAxis == GridLayoutGroup.Axis.Horizontal) rows = (int)Math.Ceiling(count / (float)Math.Max(1, cols));
            else rows = Math.Max(1, (int)((h + g.spacing.y + 0.001f) / (g.cellSize.y + g.spacing.y)));
            cols = Math.Max(1, cols); rows = Math.Max(1, rows);
        }

        static void SetAlong(Godot.Control c, int axis, float pos, float size)
        {
            if (axis == 0) { c.AnchorLeft = 0; c.AnchorRight = 0; c.OffsetLeft = pos; c.OffsetRight = pos + size; }
            else { c.AnchorTop = 0; c.AnchorBottom = 0; c.OffsetTop = pos; c.OffsetBottom = pos + size; }
        }
        static float SizeOf(Godot.Control c, int axis) => axis == 0 ? c.OffsetRight - c.OffsetLeft : c.OffsetBottom - c.OffsetTop;

        // Top-down: places the children of a group along one axis.
        static void SetLayout(Godot.Control c, LayoutGroup g, int axis)
        {
            var kids = LayoutChildren(c);
            float size = axis == 0 ? c.Size.X : c.Size.Y;
            float padStart = axis == 0 ? g.padding.left : g.padding.top, padEnd = axis == 0 ? g.padding.right : g.padding.bottom;
            if (g is GridLayoutGroup grid)
            {
                SetGrid(c, grid, kids, axis);
                return;
            }
            var hv = (HorizontalOrVerticalLayoutGroup)g;
            bool alongOther = (axis == 1) != g.isVertical;
            bool control = axis == 0 ? hv.childControlWidth : hv.childControlHeight;
            bool expand = axis == 0 ? hv.childForceExpandWidth : hv.childForceExpandHeight;
            float align = AlignAlong(g, axis);
            float StartOffset(float requiredWithoutPadding) { float available = size - requiredWithoutPadding - padStart - padEnd; return padStart + available * align; }
            if (alongOther)
            {
                float inner = size - padStart - padEnd;
                foreach (var k in kids)
                {
                    var s = ChildSizes(k, axis, control, expand);
                    float required = Math.Min(Math.Max(inner, s.min), s.flex > 0 ? size : s.pref);
                    float start = StartOffset(required);
                    if (control) SetAlong(k, axis, start, required);
                    else SetAlong(k, axis, start + (required - SizeOf(k, axis)) * align, SizeOf(k, axis));
                }
                return;
            }
            var totals = Totals(c, g, axis);
            float pos = padStart;
            if (totals.flex == 0 && totals.pref < size) pos = StartOffset(totals.pref - padStart - padEnd);
            float lerp = 0f;
            if (totals.min != totals.pref) lerp = Math.Min(1f, Math.Max(0f, (size - totals.min) / (totals.pref - totals.min)));
            float flexMul = size > totals.pref && totals.flex > 0 ? (size - totals.pref) / totals.flex : 0f;
            var ordered = hv.reverseArrangement ? Enumerable.Reverse(kids).ToList() : kids;
            foreach (var k in ordered)
            {
                var s = ChildSizes(k, axis, control, expand);
                float childSize = s.min + (s.pref - s.min) * lerp + s.flex * flexMul;
                if (control) SetAlong(k, axis, pos, childSize);
                else SetAlong(k, axis, pos + (childSize - SizeOf(k, axis)) * align, SizeOf(k, axis));
                pos += childSize + hv.spacing;
            }
        }

        static void SetGrid(Godot.Control c, GridLayoutGroup g, List<Godot.Control> kids, int axis)
        {
            int count = kids.Count;
            Grid(g, count, c.Size, out int cols, out int rows);
            float size = axis == 0 ? c.Size.X : c.Size.Y;
            int cellsAlong = axis == 0 ? cols : rows;
            int shown = Math.Min(count, cols * rows);
            // Bounding box of the occupied cells.
            int usedCols = g.startAxis == GridLayoutGroup.Axis.Horizontal ? Math.Min(cols, shown) : (int)Math.Ceiling(shown / (float)rows);
            int usedRows = g.startAxis == GridLayoutGroup.Axis.Horizontal ? (int)Math.Ceiling(shown / (float)cols) : Math.Min(rows, shown);
            int used = axis == 0 ? usedCols : usedRows;
            float cell = axis == 0 ? g.cellSize.x : g.cellSize.y, space = axis == 0 ? g.spacing.x : g.spacing.y;
            float padStart = axis == 0 ? g.padding.left : g.padding.top, padEnd = axis == 0 ? g.padding.right : g.padding.bottom;
            float required = used * cell + Math.Max(0, used - 1) * space;
            float start = padStart + (size - padStart - padEnd - required) * AlignAlong(g, axis);
            for (int i = 0; i < count; i++)
            {
                int col, row;
                if (g.startAxis == GridLayoutGroup.Axis.Horizontal) { col = i % cols; row = i / cols; }
                else { row = i % rows; col = i / rows; }
                if ((int)g.startCorner % 2 == 1) col = usedCols - 1 - col;
                if ((int)g.startCorner / 2 == 1) row = usedRows - 1 - row;
                int index = axis == 0 ? col : row;
                SetAlong(kids[i], axis, start + (cell + space) * index, cell);
            }
        }

        // Fitter: the object takes the size its own layout (or element) asks for.
        static void ApplyFitter(Godot.Control c, int axis)
        {
            var f = FitterOf(c);
            if (f == null || !f.enabled) return;
            var mode = axis == 0 ? f.horizontalFit : f.verticalFit;
            if (mode == FitMode.Unconstrained) return;
            var s = Sizes(c, axis);
            float size = mode == FitMode.MinSize ? s.min : s.pref;
            if (axis == 0) { c.AnchorRight = c.AnchorLeft; c.OffsetRight = c.OffsetLeft + size; }
            else { c.AnchorBottom = c.AnchorTop; c.OffsetBottom = c.OffsetTop + size; }
        }

        static void RebuildAxis(Godot.Control c, int axis)
        {
            ApplyFitter(c, axis);
            var g = GroupOf(c);
            if (g != null && g.enabled) SetLayout(c, g, axis);
            foreach (var k in c.GetChildren()) if (k is Godot.Control kc && IsLayoutNode(kc)) RebuildAxis(kc, axis);
        }

        static bool IsLayoutNode(Godot.Control c) => nodes.Contains(c) || c.GetChildren().Any(k => k is Godot.Control kc && IsLayoutNode(kc));

        internal static void RebuildFrom(Godot.Node node, bool immediate)
        {
            // The top of the chain of layout nodes above it.
            var top = node as Godot.Control;
            while (top?.GetParent() is Godot.Control p && nodes.Contains(p)) top = p;
            if (top == null) return;
            signatures[top] = 0; // Dirty: done at the end of this frame (or now).
            if (immediate) { Run(top); }
        }

        static void Run(Godot.Control top)
        {
            // Fitters above the top (a fitter parent without group does not exist in practice).
            foreach (var axis in new[] { 0, 1 }) RebuildAxis(top, axis);
            signatures[top] = Signature(top);
        }

        static long Signature(Godot.Control c)
        {
            long h = 17;
            void Add(float v) { h = h * 31 + (long)Math.Round(v * 16f); }
            void Walk(Godot.Control n)
            {
                Add(n.Size.X); Add(n.Size.Y); Add(n.Visible ? 1 : 0);
                if (n is Godot.Label l) { h = h * 31 + l.Text.GetHashCode(); Add(l.GetThemeFontSize("font_size")); }
                if (n is Godot.TextureRect tr && tr.Texture != null) Add(tr.Texture.GetWidth() + tr.Texture.GetHeight());
                foreach (var k in n.GetChildren()) if (k is Godot.Control kc) Walk(kc);
                var u = Ui(n); if (u != null && u.ContainsKey("Layout")) { var g = GroupOf(n); if (g != null) { Add(g.padding.left + g.padding.top * 3 + g.padding.right * 5 + g.padding.bottom * 7); if (g is HorizontalOrVerticalLayoutGroup hv) Add(hv.spacing); } }
            }
            Walk(c);
            return h;
        }

        // Once per frame, after the scripts: roots whose signature changed are laid out again.
        internal static void Tick()
        {
            if (nodes.Count == 0) return;
            foreach (var n in nodes.ToArray())
            {
                if (!Godot.GodotObject.IsInstanceValid(n)) continue;
                if (n.GetParent() is Godot.Control p && nodes.Contains(p)) continue; // Not a root of a layout chain.
                if (!n.IsInsideTree()) continue;
                long sig = Signature(n);
                if (!signatures.TryGetValue(n, out var old) || old != sig) Run(n);
            }
        }
    }
}
