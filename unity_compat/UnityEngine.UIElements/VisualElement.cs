using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;

// UnityEngine.UIElements for imported Unity scripts: thin wrappers over the Godot controls of the ui_toolkit module.
// An element object wraps one Godot control (VisualElement, Button, Label, ...); the same control always gives the same
// wrapper, so `root.Q<Button>("play")` returns one object that scripts can keep.
// Docs: docs/godot-noa/UI_TOOLKIT.md, section "C# (Unity API)".
namespace UnityEngine.UIElements
{
    public class VisualElement : Focusable, IPanel
    {
        internal readonly Godot.Control control;
        static readonly ConditionalWeakTable<Godot.Control, VisualElement> wrappers = new ConditionalWeakTable<Godot.Control, VisualElement>();
        readonly Dictionary<Type, List<Delegate>> callbacks = new Dictionary<Type, List<Delegate>>();
        readonly HashSet<Type> hooked = new HashSet<Type>();
        InlineStyle inlineStyle;
        bool restylePending;
        bool enabled = true;
        bool clickPressed;

        readonly List<string> styleSheetPaths = new List<string>();

        public VisualElement() : this(new Godot.VisualElement(), "VisualElement") { }

        // type: the UXML type name that USS type selectors match; null for a control that already has one.
        internal VisualElement(Godot.Control control, string type)
        {
            this.control = control;
            if (type != null) Godot.UIElements.SetElementType(control, type);
            wrappers.AddOrUpdate(control, this);
        }

        // ---- Wrapping ---------------------------------------------------------------------------------------------

        // The wrapper of a Godot control (created on first use, by the control's UXML type).
        internal static VisualElement Wrap(Godot.Control c)
        {
            if (c == null) return null;
            if (wrappers.TryGetValue(c, out var existing)) return existing;
            string type = Godot.UIElements.GetElementType(c);
            switch (type)
            {
                case "Button": case "RepeatButton": return new Button(c);
                case "Label": return new Label(c);
                case "TextField": return new TextField(c);
                case "Toggle": return new Toggle(c);
                case "Slider": return new Slider(c);
                case "SliderInt": return new SliderInt(c);
                case "ProgressBar": return new ProgressBar(c);
                case "DropdownField": return new DropdownField(c);
                case "ScrollView": return new ScrollView(c);
                case "TemplateContainer": return new TemplateContainer(c);
                case "ListView": return new ListView(c);
                case "TreeView": return new TreeView(c);
                case "RadioButton": return new RadioButton(c);
                case "RadioButtonGroup": return new RadioButtonGroup(c);
                case "IntegerField": return new IntegerField(c);
                case "LongField": return new LongField(c);
                case "FloatField": return new FloatField(c);
                case "DoubleField": return new DoubleField(c);
                case "EnumField": return new EnumField(c);
                case "MinMaxSlider": return new MinMaxSlider(c);
            }
            if (c is Godot.TreeView) return new TreeView(c);
            if (c is Godot.ListView) return new ListView(c);
            return new VisualElement(c, null);
        }

        public static implicit operator bool(VisualElement e) => e != null;

        // ---- Identity ---------------------------------------------------------------------------------------------

        public string name
        {
            get => Godot.UIElements.GetElementName(control);
            set { Godot.UIElements.SetElementName(control, value ?? ""); QueueRestyle(); }
        }
        public string tooltip { get => control.TooltipText; set => control.TooltipText = value ?? ""; }
        public object userData { get; set; }
        public string viewDataKey { get; set; }
        public string typeName => Godot.UIElements.GetElementType(control);

        public IEnumerable<string> GetClasses() => Godot.UIElements.GetClassList(control);
        public void AddToClassList(string className) { Godot.UIElements.AddToClassList(control, className); QueueRestyle(); }
        public void RemoveFromClassList(string className) { Godot.UIElements.RemoveFromClassList(control, className); QueueRestyle(); }
        public bool ClassListContains(string className) => Godot.UIElements.ClassListContains(control, className);
        public void ToggleInClassList(string className) { Godot.UIElements.ToggleInClassList(control, className); QueueRestyle(); }
        public void EnableInClassList(string className, bool enable) { if (enable) AddToClassList(className); else RemoveFromClassList(className); }

        // ---- State ------------------------------------------------------------------------------------------------

        public bool enabledSelf => enabled;
        public bool enabledInHierarchy
        {
            get { for (var e = this; e != null; e = e.parent) if (!e.enabled) return false; return true; }
        }
        public void SetEnabled(bool value) { enabled = value; Godot.UIElements.SetEnabled(control, value); }

        bool visibleFlag = true;
        public bool visible
        {
            get => visibleFlag;
            set { visibleFlag = value; SetInlineStyle("visibility", value ? "" : "hidden"); }
        }
        public PickingMode pickingMode
        {
            get => control.MouseFilter == Godot.Control.MouseFilterEnum.Ignore ? PickingMode.Ignore : PickingMode.Position;
            set => control.MouseFilter = value == PickingMode.Ignore ? Godot.Control.MouseFilterEnum.Ignore : Godot.Control.MouseFilterEnum.Pass;
        }
        public override bool focusable
        {
            get => control.FocusMode != Godot.Control.FocusModeEnum.None;
            set => control.FocusMode = value ? Godot.Control.FocusModeEnum.All : Godot.Control.FocusModeEnum.None;
        }
        public override void Focus() { control.GrabFocus(); }
        public override void Blur() { control.ReleaseFocus(); }
        public override bool canGrabFocus => focusable && control.IsVisibleInTree();
        public override FocusController focusController => new FocusController(this);
        VisualElement IPanel.visualTree => this;
        FocusController IPanel.focusController => focusController;
        VisualElement IPanel.Pick(Vector2 point) => this;
        public void AddManipulator(IManipulator manipulator) { if (manipulator != null) manipulator.target = this; }
        public void RemoveManipulator(IManipulator manipulator) { if (manipulator != null && manipulator.target == this) manipulator.target = null; }

        // Unity's creation types of a custom element: public new class UxmlFactory : UxmlFactory<MyElement, UxmlTraits> {}.
        public class UxmlFactory : UxmlFactory<VisualElement, UxmlTraits> { }
        public new class UxmlTraits : UnityEngine.UIElements.UxmlTraits { }

        // ---- Style ------------------------------------------------------------------------------------------------

        public InlineStyle style => inlineStyle ?? (inlineStyle = new InlineStyle(this));
        public ResolvedStyle resolvedStyle => new ResolvedStyle(this);
        public VisualElementStyleSheetSet styleSheets => new VisualElementStyleSheetSet(this);

        internal void SetInlineStyle(string property, string uss)
        {
            Godot.UIElements.SetStyleProperty(control, property, uss);
            QueueRestyle();
        }

        // Several style changes in one frame cause one restyle.
        internal void QueueRestyle()
        {
            if (restylePending || !Godot.GodotObject.IsInstanceValid(control)) return;
            restylePending = true;
            Godot.Callable.From(() =>
            {
                restylePending = false;
                if (Godot.GodotObject.IsInstanceValid(control) && control.IsInsideTree()) Godot.UIElements.Restyle(control);
            }).CallDeferred();
        }

        // ---- Hierarchy --------------------------------------------------------------------------------------------

        public virtual VisualElement contentContainer => this;
        // A field with a label sits in a "BaseField" row (caption + field). The row is an implementation detail: the field is
        // what Unity code sees as the child, and the parent of the field is the container around the row.
        internal static bool IsFieldRow(Godot.Node n) => n is Godot.VisualElement ve && Godot.UIElements.GetElementType(ve) == "BaseField";
        internal static Godot.Control FieldIn(Godot.Control row)
        {
            foreach (var c in row.GetChildren()) if (c is Godot.Control ctl && Godot.UIElements.ClassListContains(ctl, "unity-base-field__input")) return ctl;
            return null;
        }
        internal static Godot.Control OuterOf(Godot.Control c)
        {
            var p = c.GetParent() as Godot.Control;
            return p != null && IsFieldRow(p) && FieldIn(p) == c ? p : c;
        }
        internal Godot.Control outer => OuterOf(control);

        public VisualElement parent => Wrap(outer.GetParent() as Godot.Control);
        public int childCount => ChildControls(contentContainer.control).Count();
        public VisualElement this[int index] => Wrap(ChildControls(contentContainer.control).ElementAt(index));

        static IEnumerable<Godot.Control> ChildControls(Godot.Node node)
        {
            foreach (var c in node.GetChildren())
            {
                if (!(c is Godot.Control ctl)) continue;
                if (IsFieldRow(ctl)) { var field = FieldIn(ctl); if (field != null) yield return field; }
                else yield return ctl;
            }
        }

        static IEnumerable<Godot.Control> RawChildren(Godot.Node node)
        {
            foreach (var c in node.GetChildren()) if (c is Godot.Control ctl) yield return ctl;
        }

        public IEnumerable<VisualElement> Children() { foreach (var c in ChildControls(contentContainer.control).ToList()) yield return Wrap(c); }
        public int IndexOf(VisualElement element) => ChildControls(contentContainer.control).ToList().IndexOf(element.control);
        public VisualElement ElementAt(int index) => this[index];

        public void Add(VisualElement child) { Insert(int.MaxValue, child); }
        // Unity's "hierarchy" accessor: the same child operations, but on the element itself, not its content container.
        public Hierarchy hierarchy => new Hierarchy(this);
        public void Insert(int index, VisualElement child)
        {
            if (child == null) throw new ArgumentNullException(nameof(child));
            child.RemoveFromHierarchy();
            var host = contentContainer.control;
            host.AddChild(child.outer);
            var existing = ChildControls(host).ToList();
            existing.Remove(child.control);
            if (index < existing.Count) host.MoveChild(child.outer, OuterOf(existing[index]).GetIndex());
            child.OnAttached(this);
            if (child.control.IsInsideTree()) Godot.UIElements.Restyle(child.outer);
        }
        // Lets a control react to getting a parent (a RadioButton joins the group it is added to).
        internal virtual void OnAttached(VisualElement newParent) { }
        public void Remove(VisualElement child) { if (child != null && child.outer.GetParent() == contentContainer.control) contentContainer.control.RemoveChild(child.outer); }
        public void RemoveAt(int index) => Remove(this[index]);
        public void Clear() { foreach (var c in ChildControls(contentContainer.control).ToList()) { var o = OuterOf(c); contentContainer.control.RemoveChild(o); o.QueueFree(); } }
        public void RemoveFromHierarchy() { outer.GetParent()?.RemoveChild(outer); }
        public void BringToFront() { outer.GetParent()?.MoveChild(outer, -1); }
        public void SendToBack() { outer.GetParent()?.MoveChild(outer, 0); }
        public bool Contains(VisualElement child) { for (var e = child; e != null; e = e.parent) if (e == this) return true; return false; }
        public VisualElement panel => control.IsInsideTree() ? this : null;

        // ---- Queries ----------------------------------------------------------------------------------------------

        public VisualElement Q(string name = null, string className = null) => Query<VisualElement>(name, className).First();
        public T Q<T>(string name = null, string className = null) where T : VisualElement => Query<T>(name, className).First();
        public VisualElement Q(string name, params string[] classNames) => Q(name, classNames.Length > 0 ? classNames[0] : null);
        public UQueryBuilder<T> Query<T>(string name = null, string className = null) where T : VisualElement => new UQueryBuilder<T>(this, name, className);
        public UQueryBuilder<VisualElement> Query(string name = null, string className = null) => new UQueryBuilder<VisualElement>(this, name, className);

        internal IEnumerable<VisualElement> Descendants()
        {
            // Walks the raw tree; a field row is skipped but its caption and field are visited.
            var stack = new Stack<Godot.Control>();
            foreach (var c in RawChildren(control).Reverse()) stack.Push(c);
            while (stack.Count > 0)
            {
                var c = stack.Pop();
                if (!IsFieldRow(c)) yield return Wrap(c);
                foreach (var ch in RawChildren(c).Reverse()) stack.Push(ch);
            }
        }

        // ---- Events -----------------------------------------------------------------------------------------------

        public override void RegisterCallback<T>(EventCallback<T> callback, TrickleDown useTrickleDown = TrickleDown.NoTrickleDown)
        {
            if (!callbacks.TryGetValue(typeof(T), out var list)) callbacks[typeof(T)] = list = new List<Delegate>();
            if (list.Contains(callback)) return; // Unity ignores the same callback registered twice.
            list.Add(callback);
            Hook(typeof(T));
        }
        public void RegisterCallback<T, TUser>(EventCallback<T, TUser> callback, TUser userArgs, TrickleDown useTrickleDown = TrickleDown.NoTrickleDown) where T : EventBase
        {
            RegisterCallback<T>(e => callback(e, userArgs), useTrickleDown);
        }
        public override void UnregisterCallback<T>(EventCallback<T> callback, TrickleDown useTrickleDown = TrickleDown.NoTrickleDown)
        {
            if (callbacks.TryGetValue(typeof(T), out var list)) list.Remove(callback);
        }

        internal void Dispatch<T>(T evt) where T : EventBase
        {
            if (!callbacks.TryGetValue(typeof(T), out var list)) return;
            evt.target = this; evt.currentTarget = this;
            foreach (var d in list.ToArray()) { ((EventCallback<T>)d)(evt); if (evt.isPropagationStopped) break; }
        }

        internal bool HasCallbacks(Type t) => callbacks.TryGetValue(t, out var l) && l.Count > 0;

        // Connects the Godot signal behind an event type the first time a callback for it is registered.
        void Hook(Type type)
        {
            if (!hooked.Add(type)) return;
            if (type.IsGenericType && type.GetGenericTypeDefinition() == typeof(ChangeEvent<>)) { HookChange(); return; }
            if (type == typeof(ClickEvent))
            {
                if (control is Godot.BaseButton button) button.Pressed += () => Dispatch(new ClickEvent { position = Px.ToUnity(control.GetGlobalMousePosition()), localPosition = Px.ToUnity(control.GetLocalMousePosition()), button = 0 });
                else { MakePickable(); HookInput(OnClickInput); }
            }
            else if (type == typeof(MouseDownEvent) || type == typeof(MouseUpEvent) || type == typeof(PointerDownEvent) || type == typeof(PointerUpEvent))
            {
                MakePickable();
                HookInput(OnMouseInput);
            }
            else if (type == typeof(MouseEnterEvent) || type == typeof(PointerEnterEvent)) { hooked.Add(typeof(MouseEnterEvent)); hooked.Add(typeof(PointerEnterEvent)); MakePickable(); control.MouseEntered += () => { Dispatch(new MouseEnterEvent()); Dispatch(new PointerEnterEvent()); }; }
            else if (type == typeof(MouseLeaveEvent) || type == typeof(PointerLeaveEvent)) { hooked.Add(typeof(MouseLeaveEvent)); hooked.Add(typeof(PointerLeaveEvent)); MakePickable(); control.MouseExited += () => { Dispatch(new MouseLeaveEvent()); Dispatch(new PointerLeaveEvent()); }; }
            else if (type == typeof(FocusEvent)) control.FocusEntered += () => Dispatch(new FocusEvent());
            else if (type == typeof(BlurEvent)) control.FocusExited += () => Dispatch(new BlurEvent());
            else if (type == typeof(AttachToPanelEvent)) control.TreeEntered += () => Dispatch(new AttachToPanelEvent());
            else if (type == typeof(DetachFromPanelEvent)) control.TreeExiting += () => Dispatch(new DetachFromPanelEvent());
            else if (type == typeof(MouseMoveEvent) || type == typeof(PointerMoveEvent) || type == typeof(WheelEvent) || type == typeof(KeyUpEvent)) { MakePickable(); HookInput(OnExtraInput); }
            else if (type == typeof(FocusInEvent)) control.FocusEntered += () => Dispatch(new FocusInEvent());
            else if (type == typeof(FocusOutEvent)) control.FocusExited += () => Dispatch(new FocusOutEvent());
            else if (type == typeof(GeometryChangedEvent)) control.Resized += () => Dispatch(new GeometryChangedEvent());
            else if (type == typeof(KeyDownEvent)) HookInput(OnKeyInput);
            else if (typeof(NavigationEventBase).IsAssignableFrom(type) && navHooked == false) { navHooked = true; HookInput(OnNavigationInput); }
        }

        // Several event types share one input handler; the signal is connected to it once per element.
        readonly HashSet<string> inputHooks = new HashSet<string>();
        void HookInput(Godot.Control.GuiInputEventHandler handler)
        {
            if (inputHooks.Add(handler.Method.Name)) control.GuiInput += handler;
        }

        bool navHooked;
        void OnNavigationInput(Godot.InputEvent e)
        {
            if (!e.IsPressed()) return;
            if (e.IsAction("ui_cancel")) Dispatch(new NavigationCancelEvent());
            else if (e.IsAction("ui_accept")) Dispatch(new NavigationSubmitEvent());
            else if (e.IsAction("ui_left")) Dispatch(new NavigationMoveEvent { direction = NavigationMoveEventDirection.Left });
            else if (e.IsAction("ui_right")) Dispatch(new NavigationMoveEvent { direction = NavigationMoveEventDirection.Right });
            else if (e.IsAction("ui_up")) Dispatch(new NavigationMoveEvent { direction = NavigationMoveEventDirection.Up });
            else if (e.IsAction("ui_down")) Dispatch(new NavigationMoveEvent { direction = NavigationMoveEventDirection.Down });
        }

        // Elements ignore the mouse until a script asks for pointer events (Labels and images stay click-through).
        void MakePickable()
        {
            if (control.MouseFilter == Godot.Control.MouseFilterEnum.Ignore) control.MouseFilter = Godot.Control.MouseFilterEnum.Pass;
        }

        void OnClickInput(Godot.InputEvent e)
        {
            if (e is Godot.InputEventMouseButton mb && mb.ButtonIndex == Godot.MouseButton.Left)
            {
                if (mb.Pressed) clickPressed = true;
                else if (clickPressed)
                {
                    clickPressed = false;
                    if (new Godot.Rect2(Godot.Vector2.Zero, control.Size).HasPoint(mb.Position))
                        Dispatch(new ClickEvent { position = Px.ToUnity(mb.GlobalPosition), localPosition = Px.ToUnity(mb.Position), clickCount = mb.DoubleClick ? 2 : 1 });
                }
            }
        }

        void OnMouseInput(Godot.InputEvent e)
        {
            if (!(e is Godot.InputEventMouseButton mb)) return;
            int button = mb.ButtonIndex == Godot.MouseButton.Left ? 0 : mb.ButtonIndex == Godot.MouseButton.Right ? 1 : 2;
            if (mb.Pressed)
            {
                Dispatch(new MouseDownEvent { mousePosition = Px.ToUnity(mb.GlobalPosition), localMousePosition = Px.ToUnity(mb.Position), button = button, clickCount = mb.DoubleClick ? 2 : 1 });
                Dispatch(new PointerDownEvent { mousePosition = Px.ToUnity(mb.GlobalPosition), localMousePosition = Px.ToUnity(mb.Position), button = button });
            }
            else
            {
                Dispatch(new MouseUpEvent { mousePosition = Px.ToUnity(mb.GlobalPosition), localMousePosition = Px.ToUnity(mb.Position), button = button });
                Dispatch(new PointerUpEvent { mousePosition = Px.ToUnity(mb.GlobalPosition), localMousePosition = Px.ToUnity(mb.Position), button = button });
            }
        }

        void OnExtraInput(Godot.InputEvent e)
        {
            if (e is Godot.InputEventMouseMotion mm)
            {
                Dispatch(new MouseMoveEvent { mousePosition = Px.ToUnity(mm.GlobalPosition), localMousePosition = Px.ToUnity(mm.Position) });
                Dispatch(new PointerMoveEvent { mousePosition = Px.ToUnity(mm.GlobalPosition), localMousePosition = Px.ToUnity(mm.Position) });
            }
            else if (e is Godot.InputEventMouseButton mb && mb.Pressed && (mb.ButtonIndex == Godot.MouseButton.WheelUp || mb.ButtonIndex == Godot.MouseButton.WheelDown))
                Dispatch(new WheelEvent { delta = new Vector3(0f, mb.ButtonIndex == Godot.MouseButton.WheelUp ? -1f : 1f, 0f), mousePosition = Px.ToUnity(mb.GlobalPosition) });
            else if (e is Godot.InputEventKey key && !key.Pressed)
                Dispatch(new KeyUpEvent { keyCode = ToKeyCode(key.Keycode), character = key.Unicode > 0 ? (char)key.Unicode : '\0', shiftKey = key.ShiftPressed, ctrlKey = key.CtrlPressed, altKey = key.AltPressed });
        }

        void OnKeyInput(Godot.InputEvent e)
        {
            if (!(e is Godot.InputEventKey key) || !key.Pressed) return;
            Dispatch(new KeyDownEvent { keyCode = ToKeyCode(key.Keycode), character = key.Unicode > 0 ? (char)key.Unicode : '\0', shiftKey = key.ShiftPressed, ctrlKey = key.CtrlPressed, altKey = key.AltPressed });
        }

        static KeyCode ToKeyCode(Godot.Key k)
        {
            if (k >= Godot.Key.A && k <= Godot.Key.Z) return (KeyCode)((int)KeyCode.A + (k - Godot.Key.A));
            if (k >= Godot.Key.Key0 && k <= Godot.Key.Key9) return (KeyCode)((int)KeyCode.Alpha0 + (k - Godot.Key.Key0));
            switch (k)
            {
                case Godot.Key.Enter: case Godot.Key.KpEnter: return KeyCode.Return;
                case Godot.Key.Escape: return KeyCode.Escape;
                case Godot.Key.Space: return KeyCode.Space;
                case Godot.Key.Tab: return KeyCode.Tab;
                case Godot.Key.Backspace: return KeyCode.Backspace;
                case Godot.Key.Delete: return KeyCode.Delete;
                case Godot.Key.Up: return KeyCode.UpArrow;
                case Godot.Key.Down: return KeyCode.DownArrow;
                case Godot.Key.Left: return KeyCode.LeftArrow;
                case Godot.Key.Right: return KeyCode.RightArrow;
            }
            return KeyCode.None;
        }

        // Value controls connect their own signals here.
        internal virtual void HookChange() { }

        // ---- Scheduler --------------------------------------------------------------------------------------------

        public IVisualElementScheduler schedule => new VisualElementScheduler(this);

        // ---- Data binding -----------------------------------------------------------------------------------------

        readonly Dictionary<string, Binding> bindings = new Dictionary<string, Binding>();
        object dataSourceObject;
        PropertyPath dataSourcePathValue;

        // The object that bindings of this element and its children read from and write to.
        public object dataSource
        {
            get => dataSourceObject;
            set
            {
                dataSourceObject = value;
                Godot.UIBinding.SetDataSource(control, UnityDataSourceProxy.ToVariant(value));
            }
        }
        public PropertyPath dataSourcePath
        {
            get => dataSourcePathValue;
            set { dataSourcePathValue = value; Godot.UIBinding.SetDataSourcePath(control, value.ToString()); }
        }
        public void SetBinding(string property, Binding binding)
        {
            if (binding == null) { ClearBinding(property); return; }
            bindings[property] = binding;
            ApplyBindings();
        }
        public void ClearBinding(string property) { if (bindings.Remove(property)) ApplyBindings(); }
        public void ClearBindings() { bindings.Clear(); ApplyBindings(); }
        public bool TryGetBinding(string property, out Binding binding) => bindings.TryGetValue(property, out binding);

        void ApplyBindings()
        {
            Godot.UIBinding.ClearBindings(control);
            foreach (var kv in bindings)
                if (kv.Value is DataBinding db)
                    Godot.UIBinding.AddBinding(control, kv.Key, db.dataSourcePath.ToString(), (Godot.UIBinding.BindingMode)(int)db.bindingMode);
        }

        public override string ToString() => typeName + (string.IsNullOrEmpty(name) ? "" : "#" + name);
    }

    public class TemplateContainer : VisualElement
    {
        public TemplateContainer() : base(new Godot.VisualElement(), "TemplateContainer") { }
        internal TemplateContainer(Godot.Control c) : base(c, null) { }
    }

    public struct Hierarchy
    {
        readonly VisualElement element;
        internal Hierarchy(VisualElement e) { element = e; }
        public VisualElement parent => element.parent;
        public int childCount => element.childCount;
        public VisualElement this[int key] => element[key];
        public void Add(VisualElement child) => element.Add(child);
        public void Insert(int index, VisualElement child) => element.Insert(index, child);
        public void Remove(VisualElement child) => element.Remove(child);
        public void RemoveAt(int index) => element.RemoveAt(index);
        public void Clear() => element.Clear();
        public int IndexOf(VisualElement child) => element.IndexOf(child);
        public IEnumerable<VisualElement> Children() => element.Children();
    }

    public class VisualElementStyleSheetSet
    {
        readonly VisualElement element;
        internal VisualElementStyleSheetSet(VisualElement element) { this.element = element; }
        public void Add(StyleSheet sheet) { if (sheet?.resource != null) { Godot.UIElements.AddStyleSheet(element.control, sheet.resource); element.QueueRestyle(); } }
    }

    // ---- Queries ------------------------------------------------------------------------------------------------

    public class UQueryBuilder<T> where T : VisualElement
    {
        readonly VisualElement root;
        string nameFilter, classFilter;
        readonly List<Func<T, bool>> predicates = new List<Func<T, bool>>();

        internal UQueryBuilder(VisualElement root, string name, string className) { this.root = root; nameFilter = name; classFilter = className; }

        public UQueryBuilder<T> Name(string name) { nameFilter = name; return this; }
        public UQueryBuilder<T> Class(string className) { classFilter = className; return this; }
        public UQueryBuilder<T> Where(Func<T, bool> predicate) { predicates.Add(predicate); return this; }

        IEnumerable<T> Matches()
        {
            foreach (var e in root.Descendants())
            {
                if (!(e is T t)) continue;
                if (nameFilter != null && e.name != nameFilter) continue;
                if (classFilter != null && !e.ClassListContains(classFilter)) continue;
                bool ok = true;
                foreach (var p in predicates) if (!p(t)) { ok = false; break; }
                if (ok) yield return t;
            }
        }

        public T First() => Matches().FirstOrDefault();
        public T Last() => Matches().LastOrDefault();
        public T AtIndex(int index) => Matches().ElementAtOrDefault(index);
        public List<T> ToList() => Matches().ToList();
        public void ForEach(Action<T> action) { foreach (var e in Matches().ToList()) action(e); }
        public List<TResult> ForEach<TResult>(Func<T, TResult> selector) => Matches().ToList().Select(selector).ToList();
        public int Count() => Matches().Count();
    }

    // ---- Scheduler ----------------------------------------------------------------------------------------------

    public struct TimerState { public long start; public long now; public long deltaTime => now - start; }

    public interface IVisualElementScheduledItem
    {
        VisualElement element { get; }
        bool isActive { get; }
        void Pause();
        void Resume();
        void ExecuteLater(long delayMs);
        IVisualElementScheduledItem StartingIn(long delayMs);
        IVisualElementScheduledItem Every(long intervalMs);
        IVisualElementScheduledItem Until(Func<bool> stopCondition);
    }

    public interface IVisualElementScheduler
    {
        IVisualElementScheduledItem Execute(Action<TimerState> timerUpdateEvent);
        IVisualElementScheduledItem Execute(Action updateEvent);
    }

    class VisualElementScheduler : IVisualElementScheduler
    {
        readonly VisualElement element;
        public VisualElementScheduler(VisualElement element) { this.element = element; }
        public IVisualElementScheduledItem Execute(Action updateEvent) => Start(_ => updateEvent());
        public IVisualElementScheduledItem Execute(Action<TimerState> timerUpdateEvent) => Start(timerUpdateEvent);
        IVisualElementScheduledItem Start(Action<TimerState> action) { var item = new ScheduledItem(element, action); item.Resume(); return item; }
    }

    class ScheduledItem : IVisualElementScheduledItem
    {
        readonly Action<TimerState> action;
        long delay, interval;
        Func<bool> until;
        int generation;
        public VisualElement element { get; }
        public bool isActive { get; private set; }
        public ScheduledItem(VisualElement element, Action<TimerState> action) { this.element = element; this.action = action; }

        public IVisualElementScheduledItem StartingIn(long delayMs) { delay = delayMs; Restart(); return this; }
        public IVisualElementScheduledItem Every(long intervalMs) { interval = intervalMs; Restart(); return this; }
        public IVisualElementScheduledItem Until(Func<bool> stopCondition) { until = stopCondition; return this; }
        public void ExecuteLater(long delayMs) { delay = delayMs; interval = 0; Restart(); }
        public void Pause() { isActive = false; generation++; }
        public void Resume() { if (!isActive) { isActive = true; Restart(); } }

        void Restart() { if (isActive) { generation++; Schedule(generation, delay); } }

        void Schedule(int gen, long afterMs)
        {
            var tree = Godot.Engine.GetMainLoop() as Godot.SceneTree;
            if (tree == null) return;
            long start = (long)Godot.Time.GetTicksMsec();
            tree.CreateTimer(Math.Max(0, afterMs) / 1000.0).Timeout += () =>
            {
                if (gen != generation || !isActive || !Godot.GodotObject.IsInstanceValid(element.control)) return;
                if (until != null && until()) { isActive = false; return; }
                action(new TimerState { start = start, now = (long)Godot.Time.GetTicksMsec() });
                if (interval > 0 && gen == generation && isActive) Schedule(gen, interval);
                else if (interval <= 0) isActive = false;
            };
        }
    }
}
