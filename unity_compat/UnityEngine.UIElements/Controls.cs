using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;

namespace UnityEngine.UIElements
{
    public class Label : TextElement
    {
        Godot.Label label => (Godot.Label)control;
        public Label() : this("") { }
        public Label(string text) : base(MakeLabel(text), "Label") { }
        internal Label(Godot.Control c) : base(c, null) { }
        static Godot.Label MakeLabel(string text) { var l = new Godot.Label { Text = text ?? "" }; l.MouseFilter = Godot.Control.MouseFilterEnum.Ignore; return l; }
        public override string text { get => label.Text; set { label.Text = value ?? ""; control.UpdateMinimumSize(); } }
    }

    public class Button : TextElement
    {
        Godot.Button button => (Godot.Button)control;
        Action clickedAction;
        bool clickedHooked;
        public Button() : base(new Godot.Button { FocusMode = Godot.Control.FocusModeEnum.All }, "Button") { }
        public Button(Action clickEvent) : this() { clicked += clickEvent; }
        internal Button(Godot.Control c) : base(c, null) { }
        public override string text { get => button.Text; set { button.Text = value ?? ""; control.UpdateMinimumSize(); } }
        public event Action clicked
        {
            add
            {
                clickedAction += value;
                if (!clickedHooked) { clickedHooked = true; button.Pressed += () => clickedAction?.Invoke(); }
            }
            remove { clickedAction -= value; }
        }
    }

    // Base of the controls with a value. Unity raises ChangeEvent<T> when the value changes, from code or by the user.
    public abstract class BaseField<T> : VisualElement, INotifyValueChanged<T>
    {
        protected T lastValue;
        protected BaseField(Godot.Control c, string type) : base(c, type) { }
        // The caption in front of the field. In the Godot tree it is a Label next to the control, both inside a "BaseField" row
        // (UXML `label="..."` builds that row; setting a label in code builds it on first use).
        public virtual string label
        {
            get => Caption()?.Text ?? "";
            set
            {
                var caption = Caption();
                if (string.IsNullOrEmpty(value)) { if (caption != null) caption.Visible = false; return; }
                if (caption == null) caption = CreateRow();
                caption.Text = value;
                caption.Visible = true;
            }
        }

        Godot.Label Caption()
        {
            if (!(control.GetParent() is Godot.Control row) || !IsFieldRow(row)) return null;
            foreach (var c in row.GetChildren()) if (c is Godot.Label l && Godot.UIElements.ClassListContains(l, "unity-base-field__label")) return l;
            return null;
        }

        Godot.Label CreateRow()
        {
            var row = new Godot.VisualElement();
            Godot.UIElements.SetElementType(row, "BaseField");
            Godot.UIElements.AddToClassList(row, "unity-base-field");
            var caption = new Godot.Label { MouseFilter = Godot.Control.MouseFilterEnum.Ignore };
            Godot.UIElements.SetElementType(caption, "Label");
            Godot.UIElements.AddToClassList(caption, "unity-base-field__label");
            Godot.UIElements.AddToClassList(control, "unity-base-field__input");
            var parent = control.GetParent();
            int position = parent != null ? control.GetIndex() : 0;
            if (parent != null) { parent.RemoveChild(control); parent.AddChild(row); parent.MoveChild(row, position); }
            row.AddChild(caption);
            row.AddChild(control);
            QueueRestyle();
            return caption;
        }

        protected abstract T ReadControl();
        protected abstract void WriteControl(T v);
        internal void InitLast() { lastValue = ReadControl(); }

        public T value
        {
            get => ReadControl();
            set
            {
                var previous = ReadControl();
                if (EqualityComparer<T>.Default.Equals(previous, value)) return;
                WriteControl(value);
                lastValue = ReadControl();
                RaiseChange(previous, lastValue);
            }
        }
        public void SetValueWithoutNotify(T newValue) { WriteControl(newValue); lastValue = ReadControl(); }

        protected void RaiseChange(T previous, T current) => Dispatch(new ChangeEvent<T> { previousValue = previous, newValue = current });
        // Called by the Godot signal handlers of the subclasses when the user changed the control.
        protected void UserChanged()
        {
            var current = ReadControl();
            if (EqualityComparer<T>.Default.Equals(current, lastValue)) return;
            var previous = lastValue;
            lastValue = current;
            RaiseChange(previous, current);
        }
    }

    public class TextField : BaseField<string>
    {
        bool changeHooked;
        public TextField() : this("") { }
        public TextField(string label) : base(new Godot.LineEdit(), "TextField") { this.label = label; InitLast(); }
        public TextField(int maxLength, bool multiline, bool isPasswordField, char maskChar) : this("")
        {
            this.multiline = multiline; this.isPasswordField = isPasswordField; this.maxLength = maxLength;
        }
        internal TextField(Godot.Control c) : base(c, null) { InitLast(); }

        Godot.LineEdit line => control as Godot.LineEdit;
        Godot.TextEdit area => control as Godot.TextEdit;
        protected override string ReadControl() => line != null ? line.Text : area.Text;
        protected override void WriteControl(string v) { if (line != null) line.Text = v ?? ""; else area.Text = v ?? ""; }
        public string text { get => value; set => this.value = value; }
        public bool isPasswordField { get => line != null && line.Secret; set { if (line != null) line.Secret = value; } }
        public bool isReadOnly { get => line != null ? !line.Editable : !area.Editable; set { if (line != null) line.Editable = !value; else area.Editable = !value; } }
        public int maxLength { get => line != null ? line.MaxLength : 0; set { if (line != null) line.MaxLength = Math.Max(0, value); } }
        // Multiline needs a TextEdit, which cannot replace the control behind a wrapper afterwards: set it in the constructor or in UXML.
        public bool multiline { get => area != null; set { if (value != (area != null)) Debug.LogWarning("TextField.multiline cannot be changed after creation; use multiline=\"true\" in UXML."); } }

        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            if (line != null) line.TextChanged += _ => UserChanged();
            else area.TextChanged += UserChanged;
        }
    }

    // Toggle and RadioButton: a Godot CheckBox, whose own text is the label.
    public abstract class BaseBoolField : BaseField<bool>
    {
        bool changeHooked;
        protected Godot.CheckBox box => (Godot.CheckBox)control;
        protected BaseBoolField(Godot.Control c, string type) : base(c, type) { }
        protected override bool ReadControl() => box.ButtonPressed;
        protected override void WriteControl(bool v) => box.SetPressedNoSignal(v);
        public string text { get => box.Text; set => box.Text = value ?? ""; }
        public override string label { get => box.Text; set => box.Text = value ?? ""; }
        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            box.Toggled += _ => UserChanged();
        }
    }

    public class Toggle : BaseBoolField
    {
        public Toggle() : this("") { }
        public Toggle(string label) : base(new Godot.CheckBox { Text = label ?? "" }, "Toggle") { InitLast(); }
        internal Toggle(Godot.Control c) : base(c, null) { InitLast(); }
    }

    // One option of a RadioButtonGroup. Radio buttons that share a parent group are exclusive.
    public class RadioButton : BaseBoolField
    {
        public RadioButton() : this("") { }
        public RadioButton(string label) : base(MakeBox(label), "RadioButton") { InitLast(); }
        internal RadioButton(Godot.Control c) : base(c, null) { InitLast(); }
        internal static Godot.CheckBox MakeBox(string text)
        {
            var box = new Godot.CheckBox { Text = text ?? "" };
            Godot.UIElements.AddToClassList(box, "unity-radio-button");
            return box;
        }
        internal override void OnAttached(VisualElement newParent) { (newParent as RadioButtonGroup)?.Adopt(box); }
    }

    // A group of radio buttons; value is the index of the selected one (-1 for none).
    public class RadioButtonGroup : BaseField<int>
    {
        bool changeHooked;
        public RadioButtonGroup() : base(MakeGroup(), "RadioButtonGroup") { InitLast(); }
        public RadioButtonGroup(string label, IEnumerable<string> radioButtonChoices = null) : this() { this.label = label; if (radioButtonChoices != null) choices = radioButtonChoices; }
        internal RadioButtonGroup(Godot.Control c) : base(c, null) { InitLast(); }

        static Godot.VisualElement MakeGroup()
        {
            var group = new Godot.VisualElement();
            Godot.UIElements.AddToClassList(group, "unity-radio-button-group");
            group.SetMeta("_uitk_radio_group", Godot.Variant.From(new Godot.ButtonGroup()));
            return group;
        }

        Godot.ButtonGroup Group()
        {
            if (!control.HasMeta("_uitk_radio_group")) control.SetMeta("_uitk_radio_group", Godot.Variant.From(new Godot.ButtonGroup()));
            return control.GetMeta("_uitk_radio_group").As<Godot.ButtonGroup>();
        }

        List<Godot.CheckBox> Radios() => control.GetChildren().OfType<Godot.CheckBox>().ToList();

        public IEnumerable<string> choices
        {
            get => Radios().Select(r => r.Text).ToList();
            set
            {
                foreach (var r in Radios()) { control.RemoveChild(r); r.QueueFree(); }
                foreach (var text in value ?? new string[0])
                {
                    var box = RadioButton.MakeBox(text);
                    Godot.UIElements.SetElementType(box, "RadioButton");
                    control.AddChild(box);
                    Adopt(box);
                }
                lastValue = ReadControl();
            }
        }

        internal void Adopt(Godot.CheckBox box)
        {
            box.ButtonGroup = Group();
            if (changeHooked) box.Toggled += pressed => { if (pressed) UserChanged(); };
        }

        protected override int ReadControl()
        {
            var radios = Radios();
            for (int i = 0; i < radios.Count; i++) if (radios[i].ButtonPressed) return i;
            return -1;
        }
        protected override void WriteControl(int v)
        {
            var radios = Radios();
            foreach (var r in radios) r.SetPressedNoSignal(false);
            if (v >= 0 && v < radios.Count) radios[v].SetPressedNoSignal(true);
        }
        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            foreach (var r in Radios()) r.Toggled += pressed => { if (pressed) UserChanged(); };
        }
    }

    public class Slider : BaseField<float>
    {
        bool changeHooked;
        Godot.Slider slider => (Godot.Slider)control;
        public Slider() : this(0f, 10f) { }
        public Slider(float start, float end) : base(new Godot.HSlider { MinValue = start, MaxValue = end, Step = 0 }, "Slider") { InitLast(); }
        public Slider(string label, float start = 0f, float end = 10f) : this(start, end) { this.label = label; }
        internal Slider(Godot.Control c) : base(c, null) { InitLast(); }
        protected override float ReadControl() => (float)slider.Value;
        protected override void WriteControl(float v) => slider.SetValueNoSignal(v);
        public float lowValue { get => (float)slider.MinValue; set => slider.MinValue = value; }
        public float highValue { get => (float)slider.MaxValue; set => slider.MaxValue = value; }
        public float range => highValue - lowValue;
        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            slider.ValueChanged += _ => UserChanged();
        }
    }

    public class SliderInt : BaseField<int>
    {
        bool changeHooked;
        Godot.Slider slider => (Godot.Slider)control;
        public SliderInt() : this(0, 10) { }
        public SliderInt(int start, int end) : base(new Godot.HSlider { MinValue = start, MaxValue = end, Step = 1 }, "SliderInt") { InitLast(); }
        internal SliderInt(Godot.Control c) : base(c, null) { InitLast(); }
        protected override int ReadControl() => (int)Math.Round(slider.Value);
        protected override void WriteControl(int v) => slider.SetValueNoSignal(v);
        public int lowValue { get => (int)slider.MinValue; set => slider.MinValue = value; }
        public int highValue { get => (int)slider.MaxValue; set => slider.MaxValue = value; }
        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            slider.ValueChanged += _ => UserChanged();
        }
    }

    public class ProgressBar : VisualElement, INotifyValueChanged<float>
    {
        Godot.ProgressBar bar => (Godot.ProgressBar)control;
        public ProgressBar() : base(new Godot.ProgressBar { ShowPercentage = false }, "ProgressBar") { }
        internal ProgressBar(Godot.Control c) : base(c, null) { }
        public float value
        {
            get => (float)bar.Value;
            set { var previous = (float)bar.Value; if (previous == value) return; bar.Value = value; Dispatch(new ChangeEvent<float> { previousValue = previous, newValue = (float)bar.Value }); }
        }
        public void SetValueWithoutNotify(float newValue) { bar.SetValueNoSignal(newValue); }
        public float lowValue { get => (float)bar.MinValue; set => bar.MinValue = value; }
        public float highValue { get => (float)bar.MaxValue; set => bar.MaxValue = value; }
        public string title { get; set; }
    }

    public class DropdownField : BaseField<string>
    {
        bool changeHooked;
        Godot.OptionButton option => (Godot.OptionButton)control;
        public DropdownField() : base(new Godot.OptionButton(), "DropdownField") { }
        public DropdownField(List<string> choices, int defaultIndex) : this() { this.choices = choices; index = defaultIndex; InitLast(); }
        public DropdownField(string label, List<string> choices, int defaultIndex) : this(choices, defaultIndex) { this.label = label; }
        internal DropdownField(Godot.Control c) : base(c, null) { InitLast(); }

        public List<string> choices
        {
            get { var l = new List<string>(); for (int i = 0; i < option.ItemCount; i++) l.Add(option.GetItemText(i)); return l; }
            set { option.Clear(); foreach (var c in value ?? new List<string>()) option.AddItem(c); if (option.ItemCount > 0) option.Select(0); }
        }
        public int index
        {
            get => option.Selected;
            set { if (value < 0 || value >= option.ItemCount || value == option.Selected) return; var previous = ReadControl(); option.Select(value); lastValue = ReadControl(); RaiseChange(previous, lastValue); }
        }
        protected override string ReadControl() => option.Selected >= 0 ? option.GetItemText(option.Selected) : null;
        protected override void WriteControl(string v) { for (int i = 0; i < option.ItemCount; i++) if (option.GetItemText(i) == v) { option.Select(i); return; } }
        internal override void HookChange()
        {
            if (changeHooked) return;
            changeHooked = true;
            InitLast();
            option.ItemSelected += _ => UserChanged();
        }
    }

    public enum ScrollViewMode { Vertical, Horizontal, VerticalAndHorizontal }

    public class ScrollView : VisualElement
    {
        Godot.ScrollContainer scroll => (Godot.ScrollContainer)control;
        VisualElement content;
        public ScrollView() : base(new Godot.ScrollContainer(), "ScrollView")
        {
            var inner = new Godot.VisualElement();
            Godot.UIElements.AddToClassList(inner, "unity-scroll-view__content-container");
            Godot.UIElements.SetElementType(inner, "VisualElement");
            inner.SizeFlagsHorizontal = Godot.Control.SizeFlags.ExpandFill;
            scroll.AddChild(inner);
            scroll.HorizontalScrollMode = Godot.ScrollContainer.ScrollMode.Disabled;
        }
        internal ScrollView(Godot.Control c) : base(c, null) { }
        public ScrollView(ScrollViewMode mode) : this() { this.mode = mode; }

        public override VisualElement contentContainer
        {
            get
            {
                if (content == null)
                    foreach (var c in control.GetChildren()) if (c is Godot.VisualElement ve) { content = Wrap(ve); break; }
                return content ?? this;
            }
        }
        public ScrollViewMode mode
        {
            get => scroll.HorizontalScrollMode == Godot.ScrollContainer.ScrollMode.Disabled ? ScrollViewMode.Vertical : scroll.VerticalScrollMode == Godot.ScrollContainer.ScrollMode.Disabled ? ScrollViewMode.Horizontal : ScrollViewMode.VerticalAndHorizontal;
            set
            {
                scroll.HorizontalScrollMode = value == ScrollViewMode.Vertical ? Godot.ScrollContainer.ScrollMode.Disabled : Godot.ScrollContainer.ScrollMode.Auto;
                scroll.VerticalScrollMode = value == ScrollViewMode.Horizontal ? Godot.ScrollContainer.ScrollMode.Disabled : Godot.ScrollContainer.ScrollMode.Auto;
            }
        }
        public Vector2 scrollOffset { get => new Vector2(scroll.ScrollHorizontal, scroll.ScrollVertical); set { scroll.ScrollHorizontal = (int)value.x; scroll.ScrollVertical = (int)value.y; } }
        public void ScrollTo(VisualElement child) { scroll.EnsureControlVisible(child.control); }
    }

    public enum SelectionType { None, Single, Multiple }
    public enum AlternatingRowBackground { None, ContentOnly, All }
    public enum CollectionVirtualizationMethod { FixedHeight, DynamicHeight }

    // The Godot ListView only knows how many items there are; the items stay in the script's own list and are
    // read by index in bindItem, as in Unity.
    public class ListView : VisualElement
    {
        Godot.ListView list => (Godot.ListView)control;
        IList source;
        Func<VisualElement> makeItemFunc;
        Action<VisualElement, int> bindItemFunc, unbindItemFunc;
        bool eventsHooked;

        public ListView() : base(new Godot.ListView(), "ListView") { }
        public ListView(IList itemsSource, float itemHeight = -1, Func<VisualElement> makeItem = null, Action<VisualElement, int> bindItem = null) : this()
        {
            if (itemHeight > 0) fixedItemHeight = itemHeight;
            this.makeItem = makeItem; this.bindItem = bindItem; this.itemsSource = itemsSource;
        }
        internal ListView(Godot.Control c) : base(c, null) { }

        public IList itemsSource { get => source; set { source = value; SyncCount(); } }
        public Func<VisualElement> makeItem
        {
            get => makeItemFunc;
            set { makeItemFunc = value; list.SetMakeItem(value == null ? default : Godot.Callable.From(() => (Godot.Control)value().control)); }
        }
        public Action<VisualElement, int> bindItem
        {
            get => bindItemFunc;
            set { bindItemFunc = value; list.SetBindItem(value == null ? default : Godot.Callable.From<Godot.Control, long>((c, i) => value(Wrap(c), (int)i))); }
        }
        public Action<VisualElement, int> unbindItem
        {
            get => unbindItemFunc;
            set { unbindItemFunc = value; list.SetUnbindItem(value == null ? default : Godot.Callable.From<Godot.Control, long>((c, i) => value(Wrap(c), (int)i))); }
        }
        public float fixedItemHeight { get => list.GetFixedItemHeight(); set => list.SetFixedItemHeight(value); }
        public CollectionVirtualizationMethod virtualizationMethod { get; set; }
        public SelectionType selectionType
        {
            get => (SelectionType)(int)list.GetSelectionType();
            set => list.SetSelectionType((Godot.ListView.SelectionTypeEnum)(int)value);
        }
        public AlternatingRowBackground showAlternatingRowBackgrounds
        {
            get => list.GetShowAlternatingRowBackgrounds() ? AlternatingRowBackground.ContentOnly : AlternatingRowBackground.None;
            set => list.SetShowAlternatingRowBackgrounds(value != AlternatingRowBackground.None);
        }
        public bool showBorder { get; set; } = true;
        public bool reorderable { get; set; }

        public int selectedIndex { get => list.GetSelectedIndex(); set => list.SetSelectedIndex(value); }
        public IEnumerable<int> selectedIndices => list.GetSelectedIndices();
        public object selectedItem => selectedIndex >= 0 && source != null && selectedIndex < source.Count ? source[selectedIndex] : null;
        public IEnumerable<object> selectedItems { get { foreach (var i in list.GetSelectedIndices()) if (source != null && i < source.Count) yield return source[i]; } }
        public void SetSelection(int index) => list.SetSelectedIndex(index);
        public void SetSelection(IEnumerable<int> indices) => list.SetSelectedIndices(indices.ToArray());
        public void ClearSelection() => list.ClearSelection();
        public void ScrollToItem(int index) => list.ScrollToItem(index);

        Action<IEnumerable<object>> selectionChangedAction, itemsChosenAction;
        public event Action<IEnumerable<object>> selectionChanged { add { selectionChangedAction += value; HookEvents(); } remove { selectionChangedAction -= value; } }
        public event Action<IEnumerable<object>> onSelectionChange { add { selectionChangedAction += value; HookEvents(); } remove { selectionChangedAction -= value; } }
        public event Action<IEnumerable<object>> itemsChosen { add { itemsChosenAction += value; HookEvents(); } remove { itemsChosenAction -= value; } }
        public event Action<IEnumerable<object>> onItemsChosen { add { itemsChosenAction += value; HookEvents(); } remove { itemsChosenAction -= value; } }

        void HookEvents()
        {
            if (eventsHooked) return;
            eventsHooked = true;
            list.SelectionChanged += indices => selectionChangedAction?.Invoke(indices.Where(i => source != null && i < source.Count).Select(i => source[i]).ToList());
            list.ItemChosen += i => itemsChosenAction?.Invoke(source != null && i < source.Count ? new List<object> { source[(int)i] } : new List<object>());
        }

        // The list shows as many rows as the Godot array has entries.
        void SyncCount()
        {
            var counts = new Godot.Collections.Array();
            if (source != null) for (int i = 0; i < source.Count; i++) counts.Add(i);
            list.SetItemsSource(counts);
        }
        public void Rebuild() { list.Rebuild(); SyncCount(); }
        public void RefreshItems() { SyncCount(); list.RefreshItems(); }
    }
}
